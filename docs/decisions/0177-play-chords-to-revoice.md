# 0177. Play Chords: chords played on a keyboard revoice the chosen clips

## Context

Asked (9 December): choose a MIDI clip or a marquee range, play chords on
the keyboard, and have the clip revoiced to them, with a button in the top
bar to turn it on and off; and if it can, audio clips transposed to the
chords too.

## Decision

- **Play Chords**, a toggle in the top bar beside Follow (hideable as the
  others are), and **Edit > Play Chords to Revoice**. It works on the chosen
  clips, or the Range tool's range (the "marquee" over tracks and time):
  every clip on those tracks over that stretch, so pieces cut from an audio
  clip stay in it. Chosen something else since: that's what it works on.
- **A chord** is the keys played from the first pressed until all are let
  go (the engine passes keys played in to the window, as for step input,
  0076; they're still heard).
- **Where it goes** (`playchords::slots`): the clips' MIDI chords (notes
  starting together, two pitches at least, as revoicing has it, 0158), each
  from its start to the next; with none, the harmony lane's typed chords;
  then the chords heard there; then each bar. Stopped, the chord replaces the
  one at the cursor and the cursor moves to the next; playing, the one
  where the playhead was as the chord began, so it can be played along.
- **MIDI**: each chord starting in the slot fitted to the played one
  (`chords::fitTo`): each note to the nearest note of it, every tone covered
  where there are notes enough; the chord named by the harmony code, so an
  inversion's lowest note goes to the bottom. Melody notes alone are left.
- **Audio**: cut at the slot's edges (`tools::splitClipAt`), the piece in it
  transposed by how far the root moved from the chord there before (the
  slot's MIDI chord, else the typed chord, else the one heard, else the
  key's root), the nearer way (-6 to +5, adding to what it had), switched to
  Spectral warping when it wasn't warped (transposing needs a stretcher, as
  the clip's own Transpose menu does). A single note is a root for audio.
- **The harmony lane** gets the played chord over the slot, so the new
  progression is seen, and the next audio change starts from it.
- Each chord is one undo step ("Play a Chord").

**Amended** (10 December, the musician's ask): the notes keep their rhythm and
movement. A slot is now the clips' harmony beat by beat, a new one where it
changes, a bar at most (twelve C major triplets are one slot, not twelve).
Every note starting in it keeps its start, length and velocity; its pitch
takes its part from the chord there to the played one (root, third or a
sus's 2nd or 4th, fifth, seventh or sixth); a note that's no part of it
(a passing note, a 9th) moves as the root moved; the distinct pitches keep
their order, low to high, each at the nearest octave above the one below,
so lines keep their shape; an inversion's bass goes to the lowest. Tested:
C major triplet staccatos played as E minor stay 36 staccato triplet notes
on the same beats and velocities, each triplet E, G, B; a rising arpeggio
with a passing D, played as A minor, still rises.

## Consequences

Tested: `Tests/TestPlayedChords.cpp` (slots from a clip's chords and not its
melody; A minor and an F/A inversion fitted, the next bar untouched, the
lane written; an audio clip cut in three, its middle +5 for an F over C,
then G from the typed F: -5 in all; a single note moving audio, not MIDI);
`TestOrchestra.cpp` plays chords in through the engine as a keyboard does:
two bars revoiced, the cursor moved on, one undo step each, off again only
heard. Render 65. To try on the Mac with a real keyboard, and the audio's
sound after transposing (the Spectral stretcher's).
