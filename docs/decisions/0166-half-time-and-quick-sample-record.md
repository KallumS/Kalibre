# 0166. Half Time Record and Quick Sample Record

## Context

The orchestral DAW records fast passages at half speed, and prints an instrument's
sound as audio while it's played.

## Decision

- **Transport > Record at Half Speed**: the song's tempo halved for the
  take (every tempo point), and recording starts. What's played is written
  in beats, so it plays back at full speed, on the beat. When recording
  stops the tempo comes back before the take is kept, so Undo never holds
  the halved tempo. MIDI only (armed audio is refused: audio can't be
  sped up afterwards).
- **Transport > Quick Sample Record**: the armed tracks record their MIDI;
  when recording stops, each take is played through its track's plug-ins
  (as Bounce in Place, 0080) into a 32-bit float WAV, with two seconds
  for its release, and that audio is kept on the track instead of the
  notes. One undo step, Record.

## Consequences

Tested (`TestOrchestra.cpp`). Quick Sample renders what was played just
after, rather than catching the output live: a plug-in's randomness is
its own on that pass.
