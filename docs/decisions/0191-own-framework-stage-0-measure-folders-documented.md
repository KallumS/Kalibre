# 0191. Kalibre's own framework begins: measured first, its folders in one place, every part documented

## Context

Asked (11 December): which framework Kalibre depends on, and a plan for
moving to Kalibre's own (`docs/research/OWN-FRAMEWORK.md`); then "start
stage 0, but please bear in mind that the new Kalibre framework will
require extensive documentation to make it easier for future
troubleshooting"; and, while it was being done, what it should be best at:
"large projects containing hundreds of tracks and … projects with heavy
automation and modulation. The UI should feel as snappy and responsive as
possible, with rock solid stability."

Stage 0 is measuring: a replacement for a part of JUCE is only worth making
if it's measured better, and only safe if it's measured no worse. Two
things stood in the way:

- Nothing measured Kalibre's speed the same way twice.
- Kalibre's own folder (settings, plug-in list, autosaves) was worked out in
  a dozen places, so nothing could run Kalibre on the musician's Mac without
  writing their real files. The app tests weren't run there for that reason,
  and a benchmark running more than three minutes would have autosaved over
  their own untitled song's autosave.

## Decision

- **The framework is `kf`, in `Source/Framework`**, below `Source/Engine`
  and `Source/App`, which may use it; it uses neither. A part may lean on
  JUCE while it's half-way, and says so.
- **Every part has a page in `docs/framework/`**, from its template
  (`TEMPLATE.md`): what it does in plain words, how to use it, threads, each
  system, switches, *when it goes wrong* (symptom, cause, what to do),
  measures, history. No part is merged without its page; a behaviour change
  changes the page in the same pull request. `TROUBLESHOOTING.md` goes from
  what the musician sees to the part to suspect.
- **A fifth aim, asked the same day: nothing lost, nothing worse.** Every
  feature Kalibre has with JUCE works at least as well with Kalibre's own
  parts: the same results, the same or better speed and memory, on all
  three systems. Each replacing part runs beside JUCE's behind a switch,
  keeps a parity list on its page (every feature it touches, how it's
  checked, its state), and becomes the default only when all of them pass
  on CI both ways and by hand on the Mac (`docs/framework/README.md`,
  "Proving parity").
- **The musician's four aims are the framework's**, written at the top of
  `docs/framework/README.md` with what each means for code: hundreds of
  tracks (work grows with the change, not the song), heavy automation and
  modulation (cheap per block, no matter how many points), a window that
  answers each gesture within a frame and never waits for the audio thread
  or a plug-in, and stability (no plug-in takes Kalibre down; every failure
  says where).
- **The first part: `kf::folders`** (`support()`, `music()`), which every
  place that keeps a file of Kalibre's own now asks. `useInstead (root)`,
  or the `KALIBRE_FOLDERS` environment variable, moves them all, helpers
  included. Where they are by default is unchanged on every system.
- **The app tests run in a scratch folder** (`TestAppMain.cpp` moves the
  folders first and deletes them at the end).
- **KalibreBench** (`tools/Bench.cpp`): songs made in the program, needing
  nothing installed; the engine played a block at a time with no sound card;
  measures for sound (16 to 256 tracks of Kalibre Synth, 64 to 512-sample
  blocks, and 128 tracks each with 6 automation lanes of a point every
  sixteenth and 2 LFOs), changes while playing, a 5,000-track song saved,
  read and opened, the window drawn (arrangement, a 100,000-note piano roll,
  the mixer) and an edit answered (`response.edit`), and memory. It writes
  `bench.json` and `bench.md`. CI runs it in each system's Release job,
  keeps the results as `bench-macOS`, `bench-Windows` and `bench-Linux`,
  and puts the table on the run's summary page. It doesn't yet fail a
  build: shared runners' numbers wander too much (`docs/framework/benchmark.md`).

## Consequences

- Each later stage has numbers to beat, on the same machine, with the same
  songs. The first ones, on the musician's own Mac (an M1), are in
  `docs/framework/benchmark.md`.
- The first numbers already point somewhere (`docs/framework/benchmark.md`):
  six automation lanes and two LFOs a track make 128 tracks 2.8 times the
  work; adding one track to a 128-track song holds the message thread for
  223 ms; an edit in a 5,000-track song shows 122 ms later; the engine made
  ready for 5,000 silent tracks takes 2.4 GB. Stage 2 starts there.
- A new place that keeps a file of Kalibre's must ask `kf::folders`, or a
  test or the benchmark will write the musician's real one.
- Running the app with `KALIBRE_FOLDERS` set gives a clean Kalibre without
  touching the real settings: a way to reproduce a problem with a copy of
  the musician's folder.

Tests: the app tests run in the moved folders (on CI); the benchmark was run
on the musician's Mac and their folder's 634 files listed before and after:
none changed by it.
