# 0147. AutoCC as a device

## Context

29 November: the musician asked for AutoCC (KallumS/AutoCC, their REAPER
JSFX) as a device that plays CC lines while keys are held on a MIDI
keyboard, "so the user doesn't need 3 hands to play keys and MIDI CCs".
Kalibre already had AutoCC's engine ported for the piano roll's **Auto**
button (0060), which draws the lanes after the fact; nothing played them
live.

## Decision

- **AutoCC.jsfx itself, unchanged** (`Engines/jsfx/AutoCC.jsfx`, its `main`
  at 5108ff7), as a MIDI effect under Add > Kalibre > KallumS, run by ysfx
  like Midi Evolver (0066): its own window (presets, the seven lanes, the
  envelope to draw on, the Global strip), its twenty sliders as parameters,
  its drawn curves saved with the song through its @serialize. What was
  measured in REAPER holds.
- Put **before** the instrument: each held key plays CC1, CC11, CC7 and CC21
  (and up to three lanes of the musician's own) into the instrument after
  it, timed to the sample, the note passed on after its starting value.
- **Recording**: armed for MIDI (right-click the arm button), the curves are
  recorded into the clip with the notes, as REAPER's "apply FX as MIDI"
  would. Played back through AutoCC again, they'd be sent twice: switch it
  off (⏻) for that clip's track, or arm for MIDI Input (Shift-right-click),
  which records only the keys and leaves AutoCC playing them each time.
- `Engines/engines.json` carries it, with a `ports` entry: when AutoCC.jsfx
  changes, `tools/update_engines.py` says to look at `Core/AutoCc.cpp`, the
  Auto button's port, too.
- The Auto button stays as it was: one is for playing, the other for clips
  already written.

## Consequences

Tested: it loads with its sliders and keeps its state (the JSFX test every
device has); a key held for 3.2 s takes CC1 from 91 to its peak (112 to
118, 115 by its README) rising all the way, CC11 with it, CC7 at 94 and
CC21 at 92, the note passed on once and after CC1's first value; let go, CC1
falls back to 91. Through the live path, a key played in on an armed track
with Kalibre Synth after AutoCC records the note and both curves.
Not yet tried on the Mac, or with a real keyboard and library.
