# 0171. The Run tool: runs drawn as a straight line

## Context

Asked (9 December), with a picture of the orchestral DAW's run tool: draw a straight
line in a MIDI clip to add a run or a glissando, scale-aware, and drag its
start, its end and its length. Runs were kept as one thing already (0161)
but came only from the Edit menu, since the piano roll's mouse rules are
the musician's (0009).

## Decision

- **A tool, not a new rule**: **Run**, in the piano roll's toolbox
  (Control-right-click, 0092), last. With Select, 0009's rules are as they
  were; a tool takes the left click only, so right-click still removes
  notes. No number key (1 to 9 are Cubase's), one can be given in Keys.
- **Its modes are the run's scale**: Song's Scale, Fitted to the Chords,
  Arpeggio, Chromatic, Whole Tone, Pentatonic, Glissando (0161's), so a
  drawn run is in the song's key (the top bar's Scale) unless chosen
  otherwise.
- **Drag in empty space**: a run from the press (its first note, the grid
  step under it) to the pointer (its last note, and its end). Drawn
  leftwards, the left end is still its start. At least a grid step long.
- **Every run shows as a line** from its first note's start to its end,
  in the run's own rows (`theme::edge`, thin); with the Run tool, or when
  its notes are chosen, lit (`theme::playhead`) with hollow handles at its
  ends, as the orchestral DAW draws it.
- **Drag a handle**: the start moves the first note and when it falls (the
  end stays); the end moves the last note and the length. **Drag the line**:
  the whole run, by grid steps and rows. **Click** a run: its notes chosen
  and Edit the Run… asked (scale, velocities, Make Ordinary Notes).
  Command: off the grid. The end being dragged is heard as it reaches a
  new note.
- **One undo step a drag**: the run is made again as the drag goes (so
  what's seen is what will be heard, chord-following included) and
  `applyLive` makes it one step: Draw a Run, Change Run, Move Run.

Not taken from the orchestral DAW: its run panel's own root key and note picker (the
song's scale is the run's, as with every scale-aware thing in Kalibre), and
its Swell dynamics (a run goes from one velocity to another).

Amended (0173): a chosen run's ends drag with the Select tool too.

## Consequences

Tested (`TestTools.cpp`): a run drawn in C major is in C major; its end, its
start and its line dragged; each one undo step; a glissando in the tool's
last mode; a click asks about the run. Render 63, and the toolbox's (29).
