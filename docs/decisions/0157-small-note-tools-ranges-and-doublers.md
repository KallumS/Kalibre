# 0157. Small note tools, note colours, chord tones, ranges, who doubles a note

## Context

9 December: the musician read through an orchestral DAW (`docs/research/ORCHESTRAL-DAW.md`) and asked for its ideas that fit Kalibre. Among
them, small things for writing for an orchestra: doubling notes at the
octave, tidying played-in duplicates, naming and copying tracks in batches,
seeing each note's place in its chord, colouring notes by how hard or which
note, an instrument's range shown, who else plays a note, and recording on
with the same instruments.

## Decision

Kalibre's way, in `Core/NoteTools.*` (no JUCE), the Controller's
`Orchestra.cpp`, and the piano roll:

- **Edit > Double an Octave Up / Down**: a copy of each chosen note (or the
  clip's every note) an octave away, unless it'd leave the keyboard or that
  note is there already. One undo step.
- **Edit > Remove Duplicate Notes**: notes of one pitch starting within a
  1/128 of each other become one, the longest, at the loudest velocity.
  Nothing done, no undo step.
- **Track > Rename the Chosen Tracks…**: one name, numbered in order (Horn
  1 to 4; a name ending in a number counts on from it). **Duplicate Several
  Times…**: each chosen track copied n times, numbered on.
- **View > Note Colours**: by track (as before), by velocity (the track
  colours' blue when soft through teal, green, amber to red when hard), or
  by pitch (twelve hues round the circle, every C alike). Theme functions
  `velocityColour` and `pitchColour`; notes are content, so the note's name
  is on `underWords`. Kept between songs.
- **View > Chord Tones on Notes**: a badge at each note's end, R, 3, b3, 5,
  b7, 7, 9, #11, 13, 6, bb7: what it is in the chord sounding when it
  starts (all pitched tracks, the note itself included; a chord typed on
  the harmony lane says it outright, 0158). The chord's own tones in text,
  extensions in secondary text. Kept between songs.
- **Playable ranges**: a track's instrument's lowest and highest notes, by
  its name (sounding ranges from the orchestration books: some 80
  instruments, plurals and shorthands, "Vlns", "Bcl", "Tbn") or set on the
  track (**Track > Playable Range…**, note names, middle C is C3). The
  piano roll veils the keys and rows outside it. Kept in the song
  (`Track::rangeLow`, `rangeHigh`).
- **Who doubles a note**: a note pointed at in the piano roll finds the
  tracks playing the same note at the same time, or the same note in
  octaves (drums aren't doubling); in the arrangement each is outlined
  where it plays it, "Doubles it" or "Doubles it in octaves", and the
  message line names them, whatever's chosen.
- **Track > Carry On in the Same Combination**: the chosen note's track and
  those doubling it are chosen and armed for MIDI (others disarmed): every
  armed track hears the keyboard (the engine connects MIDI in to each), so
  the next phrase is played by the same combination. One undo step.

## Consequences

Tested (`TestNoteTools.cpp`, `TestOrchestra.cpp`). The orchestral DAW's voice
separation, pipette and colour palette are bigger and aren't here; Kalibre
already explodes chords to tracks (0075) and splits them live (0083).
