# The benchmark (KalibreBench)

**In one sentence:** how fast Kalibre is, measured the same way on every
build and every system, so a change to the framework is proved better, or
at least no worse, before it's kept.

**Status:** Kalibre's own (stage 0). **Code:** `tools/Bench.cpp` ·
**On CI:** each system's Release job, results kept as `bench-macOS`,
`bench-Windows`, `bench-Linux` · **Decision:** 0191

## What it does

It makes its own songs, so it needs nothing installed and every system
plays the same ones, and runs Kalibre's real engine, controller and window
on them, timing each part. No sound card: the engine is called a block at a
time, as the sound card would, but as fast as it will go, and each call is
timed. Before it starts it moves Kalibre's folders to a scratch folder
([folders.md](folders.md)) and deletes that at the end, so it never
touches the musician's settings, plug-in list or autosaves.

The songs:

- **Plain**: 16 to 256 tracks, each with Kalibre Synth playing a 16-bar
  clip of 64 notes, looping.
- **Automated**: 128 of those tracks, each with six automation lanes
  (volume, pan, and the synth's Osc Mix, Cutoff, Resonance and Key Track),
  a point every sixteenth note (1,024 points a lane), and two LFOs moving
  three more of the synth's controls. As a heavily produced song's tracks
  are.
- **Big**: 5,000 tracks in folders of 50, 20 notes each, and one clip of
  100,000 notes, with no instruments: a big orchestral template's size
  (0175).

## How to run it

```sh
cmake --build build --target KalibreBench     # a Release build for numbers to keep
./build/KalibreBench_artefacts/Release/KalibreBench out-folder
./build/KalibreBench_artefacts/Release/KalibreBench out-folder --quick   # seconds: a check that it runs
./build/KalibreBench_artefacts/Release/KalibreBench out-folder --apart   # only plug-ins in Kalibre against apart (0192)
./build/KalibreBench_artefacts/Release/KalibreBench out-folder --apart-long   # one long measure (64 apart, 64 samples), to profile
./build/KalibreBench_artefacts/Release/KalibreBench out-folder --changes   # only the changes, at 128 and 2,000 tracks (stage 2, layer 3)
./build/KalibreBench_artefacts/Release/KalibreBench out-folder --screen [seconds]   # only the window on the real screen (stage 5, 0196); a window opens for a few seconds
./build/KalibreBench_artefacts/Release/KalibreBench out-folder --automation [seconds [only]]   # 128 tracks plain and automated (layer 4); "only": the automated alone, to profile
./build/KalibreBench_artefacts/Release/KalibreBench out-folder --song song.kalibre [seconds [samples]]   # a real song with its real plug-ins (0202)
./build/KalibreBench_artefacts/Release/KalibreBench out-folder --mix tracks [seconds [samples]]   # a mix made here of the plug-ins the musician uses most
```

`--song` and `--mix` open real plug-ins, listed in the file `KALIBRE_BENCH_PLUGINS`
names (a copy of Kalibre's `Plug-ins.xml`), and play them at a sound card's
pace, stopped and then playing. Never on CI, which has none. They read:

| In the environment | What it does |
| --- | --- |
| `KALIBRE_BENCH_ADAPTIVE=on` | Loading as needed (0167) on. It decides what's loaded at all, so it's off unless asked for and printed with every result |
| `KALIBRE_BENCH_CLIPS=40` | Notes given to the first 40 tracks with an instrument, for a template with no clips: without them, loading as needed leaves everything out |
| `KALIBRE_BENCH_WARM=16` | Seconds played before it's timed; ten and a tail for plug-ins to rest |
| `KALIBRE_BENCH_PACE=off` | Blocks back to back. The Mac runs its cores slower the less there is to do, so this is the one for comparing Kalibre's own work before and after |
| `KALIBRE_RESTING=off` | Plug-ins with nothing to play played all the same (0202) |
| `KALIBRE_AHEAD=off` | Every track played in the block, none ahead of it (0204). With it on, `.load` is the block's own time and `.ahead` what's played ahead between blocks, over the same cores: the two together are the work there is |

A song is read, never written; run it on a copy all the same.

The blocks are played on a real-time thread, as a sound card's are (from
12 December; before, an ordinary one, so numbers from before then aren't
quite comparable).

(On the Mac, the program is `KalibreBench`, not an app; on Linux without a
screen, under `xvfb-run`, as on CI.) It prints each number as it goes and
writes `out-folder/bench.json` (every number with its detail and what it
was measured on) and `out-folder/bench.md` (a table). On CI the table is on
the run's summary page, and the files are in the run's artifacts.

## The measures

| Measure | What it is | The aim it serves |
| --- | --- | --- |
| `audio.<N>tracks.<block>.load` | N tracks playing, blocks of that many samples: the mean block's time over the block's length. 100% is a dropout on every block. | Hundreds of tracks |
| `audio.<N>tracks.<block>.p99` | The slowest block in a hundred, in microseconds. One over the block's length (1,333 us at 64 samples) is a click. | Hundreds of tracks |
| `automated.128tracks.128.*` | The same, for the automated song. Against `audio.128tracks.128.*`: what the automation and modulators cost. | Heavy automation and modulation |
| `audio.apart.*`, `automated.apart.*` | The same songs with every Kalibre Synth apart, each in a helper of its own (0192), plus `.late` (blocks the helpers missed) and `.helperMB` (each helper's memory). Against the same measure without `apart`: what playing apart costs. | Rock-solid stability, without losing speed |
| `change.note`, `change.volume` | A note moved, or a fader, on one track of the playing 128-track song: how long the message thread spends bringing the engine up to date. Neither changes what's connected to what. | A snappy window |
| `change.addTrack` | A track with an instrument added to a playing 128-track song: how long the message thread spends bringing the engine up to date. | Hundreds of tracks; a snappy window |
| `change.big.*` | The same three changes in a 2,000-track song (no plug-ins, in folders of 50): what grows with the song and what doesn't (`--changes` only). | Hundreds of tracks; a snappy window |
| `change.worstBlock` | The slowest 256-sample block played while those changes were made. Over 5,333 us is a click. | Stability |
| `song.save`, `song.read`, `song.size` | The big song written as a `.kalibre` file's text, read back, and the file's size. | Hundreds of tracks |
| `song.open` | The engine made ready for the big song, and memory before and after (detail). | Hundreds of tracks |
| `window.arrangement`, `window.pianoRoll`, `window.mixer` | The whole window, 1600 x 1000, drawn into a picture: the big song's arrangement, its 100,000-note clip in the piano roll, the mixer. | A snappy window |
| `response.edit` | A note moved in the big song (one undo step, as a drag ends) and the window drawn again: what the musician waits for after every gesture. One frame is 16.7 ms. | A snappy window |
| `<song>.edit`, `<song>.edit.asking` | With `--song` and `--mix`, the musician's own plug-ins: a fader moved a little as one undo step, the middle of twenty and the longest; and, for comparison, every plug-in asked for its settings. 16 SINE Players on the musician's Mac: an edit 362 ms before 0220, 16 ms after (longest 567, 26). | A snappy window |
| `ui.menu`, `ui.question`, `ui.settingsWindow`, `ui.typeOwn` (`ui.type` until 0199 layer 7) | The rest of the window (stage 5b, 0197): the Edit menu, a question (the tempo's), the Studio window, each from asked for to drawn on screen; a character typed into a text box and drawn. Left out where there's no screen. `--ui` measures only these. On the musician's Mac before 5b: 10.6, 13.6, 17.3 and 0.08 ms. `ui.typeOwn` is the same into Kalibre's own text box (layer 5): 0.078 ms, JUCE's 0.102 ms that run. `ui.type`, JUCE's text box, went with JUCE (0199 layer 7, piece 8, step e), and since then the window the menu, question and text box are measured in is Kalibre's own, as the app's; the question is timed until it's drawn in its own window. With the Mac's own menus (0199, layer 2, the default) `ui.menu` is until the menu is open on screen, then it's let go of (`uikf::closeMacMenuWhenOpen`): 36 ms on the musician's Mac (Debug). | A snappy window |
| `ui.deviceTheme` | A device's 1520 by 960 frame (a JSFX's on a Retina screen) turned into the theme, every pixel (0198), in a light theme so every colour moves. On the musician's Mac: 2.80 ms. | Devices that follow the theme without slowing the window |
| `screen.arrangement.*`, `screen.pianoRoll.*`, `screen.mixer.*` | The real window on the real screen (0196), the system's own drawing: the big song's arrangement scrolled down its tracks, its 100,000-note clip scrolled along in the piano roll, the mixer drawn again every refresh as its meters are while playing. Each moved once a screen refresh for a few seconds. `.draw` is each frame's drawing (ms), `.fps` the frames that reached the screen a second (the screen's own refreshes in detail). Left out where there's no screen. | A snappy window |
| `memory.peak` | The most memory held, with the peak after each section (detail). | Hundreds of tracks; stability |

## Reading the numbers

- **Compare on one machine.** CI's runners are shared and their numbers
  wander from run to run; the musician's Mac has other apps open. A change
  is believed when it shows on both builds run one after the other on the
  same machine, or on several CI runs. That's also why CI records the
  numbers and doesn't yet fail a build on them: once there are enough runs
  to know how much they wander, a check will fail a build that's slower
  by more than that.
- **Only Release numbers count.** Debug is two to five times slower, and
  not evenly.
- **The window's numbers are the system's own drawing**, into a picture: the
  main view in a window of Kalibre's own, off the screen, drawn as on screen
  (Core Graphics on the Mac). Until 0199 layer 7 (piece 8, step e, 20
  December 2026) they were JUCE's own software drawing, the same on every
  system, so builds before then aren't comparable on `window.*` and
  `response.edit`. They're good for comparing builds, not for saying how
  many frames a second the musician sees: `screen.*` is that (stage 5,
  0196), in a window of Kalibre's own on the screen, as the app's, since
  the same step (JUCE's window before), each frame timed from the main
  view's ground to what's drawn over it.
- **The engine plays its graph on several threads** (0078). The `threads`
  in each `audio.*` measure's detail says how many.

## The first numbers (the baseline)

On the musician's Mac, 11 December 2026: Apple M1 (8 cores), macOS 27.2,
a Release build of `claude/framework-stage-0` (Build 0, local), Kalibre
itself open and idle beside it. The engine played on 4 threads.

| Measure | Value |
| --- | ---: |
| `audio.16tracks.64.load` | 4.1% (p99 113 us of 1,333) |
| `audio.64tracks.64.load` | 9.5% (p99 225 us of 1,333) |
| `audio.64tracks.512.load` | 7.9% (p99 1,303 us of 10,667) |
| `audio.256tracks.512.load` | 31.9% (p99 4,605 us of 10,667) |
| `audio.128tracks.128.load` | 17.2% (p99 740 us of 2,667) |
| `automated.128tracks.128.load` | **48.3%** (p99 2,139 us of 2,667) |
| `change.addTrack` | **223 ms** (128 tracks) |
| `change.worstBlock` | 1,950 us of 5,333 |
| `song.save` / `song.read` | 172 ms / 222 ms, 54.5 MB |
| `song.open` | 396 ms; memory 926 MB before, **3,353 MB after** |
| `window.arrangement` / `pianoRoll` / `mixer` | 20 ms / 20 ms / 20 ms |
| `response.edit` | **122 ms** |
| `memory.peak` | 4,416 MB |

What they say, against the musician's aims:

1. **Automation and modulation are the heaviest thing in a busy song.** Six
   lanes and two LFOs on each track make the same 128 tracks 2.8 times as
   much work (17% to 48%), more than the synth itself. Its slowest blocks
   come within 20% of a click. Stage 2 starts here.
   *Since (12 December, stage 2 layer 4):* about 31% (15.5% plain): each
   lane read on from where it was, not searched for every sample, and a
   plug-in's values worked out only where its pieces start.
2. **One change costs as much as the whole song.** Adding one track to a
   128-track song takes 223 ms of the message thread, a quarter of a
   second the window can't answer, because the engine goes through the
   whole song for every change (`Engine::sync`). It should grow with the
   change, not with the song.
3. **An edit in a big song is 7 frames late.** Moving one note in the
   5,000-track song takes 122 ms before the window shows it; the drawing
   alone is 20 ms, so about 100 ms goes on bringing everything up to date
   after the edit. The aim is one frame, 16.7 ms.
4. **Silent tracks cost memory.** Making the engine ready for the
   5,000-track song, whose tracks have no instruments, took about 2.4 GB,
   roughly half a megabyte a track. Finding what that is comes first in
   stage 2.
   *Since (12 December, stage 2 layer 3):* see "Changes, after layer 3"
   below: a change now costs what it touches, about 1 ms at 128 tracks.
5. **Playing plain tracks is in good shape**: 256 tracks of a synth at a
   third of real time, and changes while playing didn't come near a click.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| It stops with "the big song didn't read back" | `file::load` couldn't read what `file::save` wrote: a bug in the song file, not the benchmark | Run the Core tests (`TestFile.cpp`); save the text to a file and read it in Kalibre |
| A number far from the last run's, nothing changed | Another program busy, a CI runner on a different machine, thermal limits on a laptop | Run it twice more; compare on one machine |
| `pluginsLoaded` in an `audio.*` detail lower than its track count | Kalibre Synth didn't load on some tracks: those tracks were silent and the number is too good | Look at the engine's loading (0167); the number can't be trusted |
| CI's Benchmark step failed but the build passed | The step doesn't fail the build yet (`continue-on-error`) | Read its log: a crash there is a real crash in Kalibre's engine or window |
| The musician's real settings changed after a run | Something keeps a file of Kalibre's without asking `kf::folders` | [folders.md](folders.md), "When it goes wrong" |

## History

- 14 December 2026: `ui.menu` waited for ever on the Mac since its own
  menus became the default (0199, layer 2): a Mac menu waits for a click.
  Build 878's benchmark ran for hours. Now it's let go of once open; each
  system's benchmark step has a 20-minute limit (Windows' 15).
- 11 December 2026: made (0191), with the first numbers above. Measures for
  hundreds of tracks, automation and modulation, and an edit answered were
  added at the musician's asking.
- 12 December 2026: blocks played on a real-time thread; `--apart` and
  `--apart-long` (plugins-apart.md, Speed).
- 13 December 2026: `screen.*` and `--screen`, the window measured on the
  real screen (stage 5, layer 1, 0196).

## Changes, after layer 3 (12 December, `--changes`, the musician's Mac, Release)

Bringing the engine up to date after one change, on the message thread
(the window waits that long). "Before" is the same build before stage 2's
layer 3; JUCE's graph is the default today, Kalibre's own is
`KALIBRE_OWN_GRAPH=on` (layer 2).

| Change | Song | Before (own graph) | JUCE's graph now | Kalibre's own now |
| --- | --- | ---: | ---: | ---: |
| A note moved | 128 tracks | 2.9 ms | 1.5 ms | 1.2 ms |
| A fader moved | 128 tracks | 2.3 ms | 0.9 ms | 1.0 ms |
| A track added | 128 tracks | 6.8 ms | 221 ms | 6.0 ms |
| A note moved | 2,000 tracks | 25.4 ms | 6.0 ms | 5.1 ms |
| A fader moved | 2,000 tracks | 25.0 ms | 5.2 ms | 4.7 ms |
| A track added | 2,000 tracks | 53.3 ms | **11,428 ms** | 25.8 ms |

Where the time had gone, and what layer 3 did about it:

- **The wiring, written out as text** to see whether it changed: 17 ms
  at 2,000 tracks, for every change. Now a list of numbers: 0.1 ms.
- **Every track's playing data made again** for every change: 5 ms at
  2,000 tracks. Now only a track that changed, or whose plug-ins, sends
  or followed faders did, or when the tempo or articulation maps change.
- **The graph's check for changes**, ten times a second, also text: 10 ms
  each time at 2,000 tracks, taken from the window. Now numbers.
- **JUCE's graph rebuilding itself**, twice for each plug-in added: about
  120 ms at 128 tracks, 11 seconds at 2,000. Kalibre's own graph doesn't:
  the reason to switch it on.

Still growing with the song when a track is added: the engine rewiring
every connection (about 9 ms at 2,000 tracks) and making a new plan (about
7 ms). Both could go further (only the connections that changed; a plan
that keeps the parts it had).

## The window on screen, before stage 5 (13 December, `--screen 4`, the musician's Mac, Release)

The real window, 1600 x 1000, on the Mac's screen (60 refreshes a second),
drawn by JUCE through Core Graphics as Kalibre is today (0196, layer 1):

| Measure | Value |
| --- | ---: |
| `screen.arrangement.draw` / `.fps` | 1.5 ms / 56 frames a second (5,000 tracks, scrolled) |
| `screen.pianoRoll.draw` / `.fps` | **448 ms / 1.4 frames a second** (a 100,000-note clip, scrolled along) |
| `screen.mixer.draw` / `.fps` | 4.7 ms / 60 frames a second |

The arrangement and the mixer keep up with the screen. The piano roll
doesn't: it draws every one of the clip's notes on every frame, the ones
off screen too, so a clip of 100,000 notes takes half a second a frame.
Layer 2 starts there.

After layer 2 (only what's seen drawn): `screen.pianoRoll.draw` 229 ms
(2.1 frames a second). The measure shows the whole clip, zoomed out, so
nearly all its 100,000 notes are on screen; zoomed in, only the few
dozen seen are drawn now.

After layer 3, `KALIBRE_CARD_DRAWING=on` (heavy frames on the graphics
card): `screen.arrangement.draw` 2.2 ms (56 frames a second),
`screen.pianoRoll.draw` **27 ms (30 a second)**, `screen.mixer.draw` 4.9 ms (60).

After layer 6, the card on by default, each frame where it's the quicker:
`screen.arrangement.draw` 1.6 ms (median frame 1.32 to 1.40 ms, JUCE's
alone 1.38 to 1.40), `screen.pianoRoll.draw` 47 to 49 ms (14 a second;
JUCE's alone 220 ms, 2 a second), `screen.mixer.draw` 4.9 ms (60). The
piano roll's heavy frames cost what they did after layer 3 (48 to 51 ms
each, measured frame by frame); the mean differs in how many light
refreshes fall in the window ([gpu.md](gpu.md)).

