# 0202. A plug-in with nothing to play rests

Status: accepted (22 December), built the same day.

## Context

The musician wants Kalibre to work "extremely well with a high number of
tracks and a low buffer rate" (21 December). Their template has 262 SINE
Players, nearly all of them silent at any moment, and every one is called
for every block, playing or stopped. The UAT of Build 935 found the same
from the other side: an empty song takes 17% of a core at rest, one with
the Lead's plug-ins 45%, and 21 tracks about a whole core, with nothing
sounding (finding 8).

The formats allow for this. A VST3 or an Audio Unit says how long it goes on
sounding after its input stops (its tail), and a host may stop calling it
after that; a CLAP says after each block whether it may sleep. Other hosts
do it as well.

## Decision

`TimedPlugin`, which every plug-in in the graph is played through, leaves
the plug-in out of a block and hands on silence when all of this is so:

1. **Nothing comes to it**: every sample of its inputs (sidechain included)
   is zero, there's no MIDI, and no automation for the block.
2. **Nothing is held**: every note it was sent has been let go, and the
   sustain pedal is up. An arpeggiator with a chord held goes on.
3. **It's silent**: every sample it gave has been zero for as long as its
   tail, its delay and ten seconds more. The ten seconds are for
   the many plug-ins that say they have no tail and have one (a delay
   between two echoes, a sampler's release).
4. **It doesn't play by itself**: one that has given sound with nothing
   coming to it and nothing held for longer than that (a drum machine or a
   sequencer running with the song, a hiss) never rests again while it's
   loaded. An effect is given fifty seconds more before that's said of it,
   as a long reverb is far likelier.
5. **Nobody's looking at it**: its window isn't open, so its meters fall and
   its knobs answer as they do now.

A plug-in that says its tail never ends is given half a minute of exact
silence, not left out of this: measured, FabFilter's effects and Kontakt 8
all say so, to be called for ever, and are silent all the same. One whose
tail truly goes on isn't silent, so goes on being played. A CLAP that says it
may sleep rests at once.

It's played again from the very block in which something comes to it: a
sample of sound, any MIDI, a parameter changed by anyone, new settings (a
patch), Play, Stop or a jump. A loop coming round to its start isn't a jump:
nothing would ever rest in a short loop. Nothing is late: whether to rest is decided
with that block's input already in hand.

Only plug-ins rest (VST3, Audio Unit, CLAP, and those run apart), and since 23
December three of the family's devices (below). Kalibre's own and the rest of the
family's are always played, as are LV2 and LADSPA, which have no way of
telling their tail.

Off while a song is exported, frozen or bounced: there, time doesn't matter
and nothing is left to a plug-in's word about its tail.

## What can be heard

Silence is **exactly zero**, not "very quiet", so a resting plug-in gives
the samples it would have given. Two things can differ afterwards, and are
the price:

- A plug-in whose movement runs free of the song (an LFO not tied to the
  tempo or to a note) stands still while it rests, so the movement is at
  another place when it wakes. It is at a different place on every play
  already.
- An instrument that starts playing by itself more than ten seconds into
  a song, having had nothing sent to it and never having done it before in
  the session, would miss its start. Play, Stop and jumps wake
  everything, so only one that waits longer than that alone is at risk.

## How it's proved

- A test plug-in that counts its calls: called while it has something to do,
  not called after, called again in the block a note, sound, a parameter or
  settings arrive, each a test that fails before the code is there.
- By cancellation: the same song played with resting and without, one taken
  from the other, is silence to the bit (`Tests/App/TestNeutral.cpp`'s way),
  with Kalibre's own devices, which have no free-running movement.
- By KalibreBench `--song` and `--mix`: the musician's template and a mix of
  their plug-ins at 64 samples, before and after.

## Progress

22 December, the musician's Mac (M1, 16 GB, 4 threads), 64 samples at a sound
card's pace. Late blocks are of 3,750 (5 seconds), each a click. **Loading as
needed** (0167, "Load Instruments Only When Needed", off on the musician's Mac)
decides what's loaded at all, so each is given both ways.

The template (282 tracks, 262 SINE Players), 40 tracks given notes:

| Loading as needed | Resting | Late, stopped | Late, playing | Load, stopped / playing | Memory |
| --- | --- | ---: | ---: | --- | ---: |
| off | off | **782** | **253** | 58% / 43% | 5.3 GB |
| off | on | 0 | 0 | 37% / 41% | 5.3 GB |
| on | off | 0 | 0 | 32% / 36% | 1.2 GB |
| on | on | 0 | 0 | 22% / 35% | 1.2 GB |

A mix of 36 tracks and 100 plug-ins (Kontakt 8, FabFilter, Baby Audio, Minimal
Audio, no SINE Player), measured before the half minute below: stopped 56% to
32%, playing 60% to 56%, as nearly everything there plays.

Seen on the way:

- FabFilter's effects and Kontakt 8 say their tail never ends: hence the half
  minute.
- TAIP, Saturn 2 and Timeless 3 give a sound far below hearing for ever
  (-147 to -171 dB) with nothing coming in, so they never rest: silence here is
  exact. Calling that silence would change the samples, so it's the
  musician's to say.

## 23 December: the family's devices

The UAT of Build 946 found Reese Basser, Reverberator and Waveshape Drawer costing about 12% of a core each,
silent. ysfx, which plays them, adds 1e-16 (-320 dB) to every sample so nothing slows down on numbers next to
nothing: their silence is never zero, and a plug-in after one was handed that and never rested either.

- **Silence is now a sound standing perfectly still**, every sample of a channel the same and below 1e-15 (-300 dB),
  going in and coming out. Zero is one such. A resting device hands on the very value it stood at, so what comes out
  is still the same to the bit.
- **Which rest is said one by one** (`JsfxSpec::rests`): EQ Drawer and Waveshape Drawer, the same to the bit as played
  on (`TestResting.cpp`), and Reese Basser, whose beating runs free of the notes and is somewhere else on every play
  already, the price said above.
- **Not Filter Drawer or Reverberator**: neither comes back the same to the bit. Filter Drawer's first 344
  samples differ by 2e-16, as its blocks begin elsewhere; Reverberator's silence is never still, moving by 4e-21.
  Neither could be heard; it's the musician's to say.
- **Never** those that can play by themselves (Transient Shuffler, Instrument Creator, Audio Drawer, Audio Gen), nor Legato
  Creator, which its other half tells of notes without Kalibre seeing.
