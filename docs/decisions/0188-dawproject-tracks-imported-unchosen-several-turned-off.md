# 0188. DAWproject tracks imported unchosen, several at once, turned off when asked

## Context

The musician (11 December), importing DAWproject tracks on a laptop: the
load went far past what the laptop has and Kalibre crashed. Loading as
needed (0167) didn't help: Import DAWproject Tracks… (0174) chose what came
in, and a chosen track always loads. Asked: tracks imported unchosen, or
turned off; a question asking whether to turn them off; and several
DAWprojects imported at once.

## Decision

- **Nothing that comes in is chosen**; the song's own choice and focus stay.
  With Load Instruments Only When Needed on, an imported instrument track
  with nothing to play waits unloaded until it's chosen.
- **Several files at once**: the chooser takes more than one; they come in
  one after another, in one undo step, folders joining by name across them
  as they do across separate imports (0174).
- **Asked first**: "Bring the tracks in turned off?", **Turned Off** (the
  default, Return), **Turned On**, **Cancel**, asked over the main window
  (`ui::present`, 0002). Turned off, every imported plug-in is switched off
  as Deactivate does (0010): not loaded, its settings from the file kept.
  This matters for tracks with clips, which loading as needed loads anyway.
- **Track > Activate Plug-ins / Deactivate Plug-ins**: every plug-in on the
  chosen tracks switched on or off, one undo step, so a few of hundreds can
  be brought to life at once. Dimmed when there's nothing to switch.

## Consequences

- A template bigger than the computer can come in without loading.
- Turned off, the tracks are silent until switched on; the message line
  says so and how.
- Tested on CI (`TestTrackKinds.cpp`): two templates in one step, every
  plug-in off and unloaded, two tracks switched on and loaded, undo; turned
  on with loading as needed, every imported track waits; the 0174 test now
  checks the song's own choice is kept. Not run on the musician's Mac (the
  app tests write its real Kalibre files).
