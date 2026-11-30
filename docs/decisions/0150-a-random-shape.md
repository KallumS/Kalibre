# 0150. A random shape

## Context

30 November: the musician asked for a modulator that makes a random curve
or shape every time it's chosen.

## Decision

- **Add > Kalibre > Modulators > Random Shape** adds a Drawn Wavetable
  (0149) named Random with a shape made by chance, a new one each time
  it's chosen. It plays like any wavetable (Rate, Phase, Sync to the
  Tempo) and can be drawn on, smoothed and printed (0148).
- **Random Shape** in a modulator's name ▾ menu, and **New Random Shape**
  under a wavetable's Shape button, give it another; one undo step each, so
  ⌘Z goes back to the one before. A modulator of another kind becomes a
  wavetable, keeping what it moves.
- `modulation::randomShape (roll)`: each roll one of four characters, so
  shapes differ in kind, not only in detail: a smooth wave (four harmonics,
  each its own size and place, about a third of rolls), steps (4, 8 or 16
  held levels, a fifth), ramps and holds (3 to 7 points around the cycle,
  some held flat, the most common), or ramps smoothed with steps cut in.
  Always 256 points, its highest at 1 or -1, so the Amount knob means
  the same for every shape. Kalibre's own dice (xorshift), so a roll is the
  same shape on every computer; the roll itself is the system's random
  number.
- Not "random" as the LFO's Random (sample and hold), which picks a new
  level every cycle: this is a fixed shape, repeated, until another is
  asked for.

## Consequences

Tested first: sixty rolls give sixty different shapes, each the same again
for the same roll, all within -1..1 and reaching it, some in steps and most
flowing. In the app: two added are different, both wavetables named
Random; a new shape is one undo step and undo brings back the last; an LFO
given one becomes a wavetable keeping its target.
