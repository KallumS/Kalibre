# 0233. A chord typed over a detected one changes the music

Status: accepted (24 December).

## Context

The musician: choose a detected chord, in audio or MIDI, type another, and the notes or the audio change to fit.

## Decision

Double-click a chord in the Chord lane (or right-click > **Change Chord…**), type another and choose **Change**. **Name Only** writes the name and leaves the music.

- **Which clips**: the chosen ones under the chord; with none chosen, every clip that has the chord there.
- **MIDI**: each note takes the part it had in the old chord (root to root, third to third), as Play Chords does (0177); a seventh is added when the new chord has one and the old hadn't. Lengths and velocities stay.
- **Audio** (`NoteMoving`, Core): the clip is cut at the chord's edges, and in that piece each note that changes is moved by itself: C to Cm moves the E down and leaves the C and G as they were. Each moment's sound is shared out between the notes heard
  in it by where their harmonics are; what doesn't move, drums and noise with it, isn't touched. When every note goes as far (C to D), the piece is simply transposed.
- The changed audio is a file of its own in the song's Audio folder. The recording itself is never changed.
- One undo step.
- **Every name Kalibre writes over a chord, it can read** (`chords::parse`, checked for each shape it can name). A 13 with its ninth altered (C13b9) has no plain ninth; C11 has no third, as Kalibre writes it (with one, it's C9(11)).

## Consequences

- Clean chords (piano, guitar, pads) change best. A full mix or heavy distortion leaves a trace of the old note, and small steps sound better than big ones.
- A looping clip changes that time round alone, so it's cut there.

## Alternatives

- **Transposing the piece by its root alone**, as Play Chords does with audio. Rejected: it can't make a major chord minor.
