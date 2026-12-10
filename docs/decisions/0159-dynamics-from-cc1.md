# 0159. Dynamics read from the CC1 line

## Context

Most orchestral libraries play their dynamics from CC1, so a track's CC1
line already says how loud each phrase is. The orchestral DAW draws it as markings
and hairpins and writes them into MusicXML. Kalibre's MusicXML carried no
markings (0057).

## Decision

- `Core/Dynamics.*`: the line's turning points with slack (a rise or fall
  smaller than 12 isn't a swell, so a hand's wobble isn't written), each
  marked pp, p, mp, mf, f or ff (six equal bands of CC1) where the level
  reaches a different one; a crescendo or diminuendo hairpin between two
  different markings.
- The CC1 lane's menu: **Show as Dynamics**: the markings and hairpins over
  the line (faint beneath). Kept between songs.
- MusicXML (0160) writes each part's markings and hairpins (`<dynamics>`,
  `<wedge>`) under the staff, where they fall.

## Consequences

Tested (`TestDynamics.cpp`). One mapping for every library (the orchestral DAW lets a
track tune it); playback is untouched.
