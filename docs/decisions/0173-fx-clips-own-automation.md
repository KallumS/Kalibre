# 0173. Each FX clip its own automation; a chosen run's ends drag with Select

## Context

The musician's answers (9 December) to the questions left by 0171 and 0172:
a run's handles should drag with the Select tool too; an FX track's effect
should end with its clip (as 0172 has it); and each FX clip takes the
track's devices and plug-ins, but each can have different automation.

## Decision

- **FX clips' automation** (`fxtracks::carryAutomation`, called by
  `Controller::apply` after every change, with the song as it was):
  - The FX track's automation lanes stay where automation is drawn,
    written (Touch, Latch, Write), copied and played, so every automation
    tool works on them as on any track, and the engine plays them as ever.
  - The points inside a clip are the clip's own: after every change each
    FX clip keeps a copy of them (`Clip::automation`, from its content's
    start, saved with the song).
  - A clip moved (its content's start changed) or new (a copy, a paste, a
    duplicate, a section moved) puts its own points where it is now, over
    what was there. Where a clip was and isn't now (moved or deleted), its
    points go, unless another clip is there.
  - Trimming or stretching a clip leaves its points where they are in time;
    a point left outside a trimmed clip is the track's.
  - Outside FX clips the effect isn't heard, so what the track's lanes do
    there doesn't matter until a clip is put there.
  - Each FX clip names what it automates ("Automated: Mix").
- **A chosen run's ends drag with Select** (0171 amended, with 0009's
  owner's leave): when a run is chosen (one of its notes clicked), its
  handles show and win over its first and last notes' edges; a drag
  changes that end as the Run tool's does, one undo step; a click on a
  handle keeps it chosen and asks nothing. With no run chosen, 0009's rules
  are as they were.
- **An FX track's effect ends with its clip** (or fades with it), as 0172
  has it: no send-style tail.

## Consequences

Tested: `Tests/TestFxTracks.cpp` (points kept by each clip, moved with it,
copied with a copy, left in time by a trim, gone with a deleted clip, the
rest untouched); `TestOrchestra.cpp` renders two clips with the gain
automated at a half and a quarter, then the first moved: the half goes
with it (unhooked, the test fails); `TestTools.cpp` drags a chosen run's
end with Select. Render 64.
