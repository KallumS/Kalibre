# 0242. A SINE Player isn't left on a combined articulation with nothing in it

## Context

After 0241, 209 of the 213 SINE tracks with settings in the musician's template played. The four left (Flutes a2, Piccolo 8va;
Flutes a2; Oboes a2; Bassoons a2) were set to "Sustains + LEG", an articulation made of others. The file doesn't say which
others, and SINE's own database doesn't either. SINE takes it as empty, saves it as `"subArticulations": ""`, and plays nothing.

## Decision

- **The instrument starts on its first articulation with samples of its own** that's switched on ("Sustains vib + LEG" for these four),
  in place of the empty combined one. It's done where 0241 mends SINE's settings (`players::sineMended`), so songs imported before are put right too.
- **Only when it's known to be empty**: its kind was missing from the file and it names no others, or SINE itself saved it as empty.
  One that names others is the musician's choice, and stays.

## Consequences

- The four tracks start on an articulation close to the one chosen, not the same: what "Sustains + LEG" was made of is lost.
- The combined articulations stay in SINE's list, still empty. A keyswitch to one is silent, until it's given articulations in SINE.
