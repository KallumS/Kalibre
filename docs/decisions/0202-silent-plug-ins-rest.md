# 0202. A plug-in with nothing to play rests

Status: being built (22 December). The numbers and what's proved go under
"Progress" as they come.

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
   loaded.
5. **Nobody's looking at it**: its window isn't open, so its meters fall and
   its knobs answer as they do now.

A plug-in that says its tail never ends doesn't rest. A CLAP that says it
may sleep rests at once, and one that says to go on doesn't rest.

It's played again from the very block in which something comes to it: a
sample of sound, any MIDI, a parameter changed by anyone, new settings (a
patch), Play, Stop or a jump. Nothing is late: whether to rest is decided
with that block's input already in hand.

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
