# 0208. Per-note expression for CLAP and VST3

Status: accepted (22 December). Follows [0042](0042-mpe.md).

## Context

On a track set to MPE, each note has its own bend, pressure and slide (0042),
sent the MPE way: every note on a MIDI channel of its own, up to 15 at once,
with that channel's bend, pressure and controller 74. A plug-in that doesn't
know MPE hears bends on odd channels. VST3 never had MIDI at all: what Kalibre
sent it became the plug-in's stand-in knobs for each channel, if it had them.

Both standards have a way of their own to say "this note, bent this much". The
musician asked for it (after JUCE, step 3).

## Decision

- **Only on tracks set to MPE**, the switch that's already there. Nothing new to
  turn on; every other track hears exactly what it did.
- **Told the plug-in's own way if it has one, else MPE as before.** VST3: a
  plug-in that lists the tuning of a note among what it takes
  (`INoteExpressionController`, `kTuningTypeID`). CLAP: a plug-in whose note
  input takes CLAP's own notes and doesn't say it takes MPE. One that says it
  takes MPE gets MPE, even if it likes CLAP's notes best: u-he's Diva, ACE and
  Bazille say both, and bend nothing told CLAP's way.
- **A plug-in told note by note isn't told MPE's zone** (the message that opens
  an MPE track). Serum 2 starts again when it hears it, which cut the first
  notes of a song, and from then on bends no note told VST3's way.
- **The turning is one small part of the framework**, `kf::midi::PerNote`: MIDI
  in, notes with numbers of their own out. Both hosts use it.
- What pressing a key and sliding along it are is asked of a VST3
  (`INoteExpressionPhysicalUIMapping`). If it doesn't say, pressure is the key's
  own pressure and slide is brightness; a plug-in with neither for slide is sent
  controller 74 as before.
- A plug-in in a process of its own (0192) is told the same.
- **Playing from exactly on a note tells what's said just before it.** A note's
  first bend goes half a millisecond before the note and its articulation's
  switch a millisecond before. Starting on the note, or looping back to it,
  jumped over them: the note played with the last articulation used, and with no
  bend. Each now says how long before its note it is (`MidiMessage::lead`), and
  a jump that lands between the two tells it at once. This was so on every
  track with an articulation map, MPE or not.
- **A note that may play early** (its timing range, 0061) has them before the
  earliest it can start, where they could come after it.

## Consequences

- Containers and splits hold effects only and are given no notes, so nothing
  there changed. The XY Morph passes it to its corners.
- Kalibre Synth and the sampler still bend all their voices together, as they
  did. Bending one note alone in them would be work of its own.
- An Audio Unit has no such way; it gets MPE.

## Real plug-ins

Tried on the musician's Mac, one note asked to bend seven semitones and its pitch
measured:

| | Bent before | Bent now |
| --- | --- | --- |
| Serum 2 (VST3) | 0.3 | 7.0 |
| Diva, ACE, Bazille (CLAP) | 0.3 to 1 (MPE is off in them until it's switched on) | the same |
| Pianoteq 9, ARP Odyssey and 13 more VST3s | none lists a note's tuning | the same MIDI as before |

Before, 0.3 is what seven semitones is of MPE's 48, in a synth that bends two: a
synth with MPE switched on inside bends right.

## How it's proved

"per-note expression (0208)": a note bent an octave up is the note an octave
up, to the bit, with another note held beside it, in a CLAP and a VST3 made for
the tests, in Kalibre and in a process of their own; a song exported from its
first note the same; a CLAP that takes MPE, and every track not set to it,
to the bit as before. "per note (0208)" and "mpe (0208)" hold the framework's
part and the timing. The switch missed on starting from a note was seen to fail
first.
