# 0178. Give the chosen notes to tracks

## Context

Asked (10 December): choose voices in the piano roll (a chord's top line,
other notes) and choose which tracks take them: a chord's top line given to
Violin 1 and Flute, other notes to other instruments. The musician asked for
it on a right-click of the notes; asked, they chose menus only, so the
piano roll's mouse rules (0009) stay as they are.

## Decision

- **Give the Chosen Notes To…** in the piano roll's **Select ▾** menu (beside
  Explode Chords to Tracks, where choosing a voice already is: top notes,
  bottom notes, roots, 3rds..., 0075) and in the Edit menu.
- **A question** (`ui::present`): a tick for every ordinary track but the
  clip's own, in song order, a folder's name before its tracks ("Strings:
  Violin 1"), in a box that scrolls at a fixed size; **Take Them Out of This
  Clip** to move rather than copy; Give or Cancel.
- **Where the notes go** (`notetools::giveTo`): at the same place in the
  song; into the track's clip there (not a looped one), lengthened to hold a
  note running past its end; else one new clip from the first note's bar to
  the bar after the last ends. Articulations (the source track's map) and
  runs (the source clip's) aren't carried. Moving takes them out of the clip
  once given. One undo step; the message line names the tracks.

## Consequences

Tested: `Tests/TestNoteTools.cpp` (into a clip there and a new one, at the
same place; moved; not to its own track or a folder; nothing chosen gives
nothing); `TestOrchestra.cpp` (the Controller: one undo step, the message,
Undo, moving). Tried in the app: a piano sketch's top notes given to
Violin 1 and Flute (three pictures in the guide).
