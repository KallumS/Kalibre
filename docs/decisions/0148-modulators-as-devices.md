# 0148. Modulators as devices, and printing them

## Context

30 November: the musician found modulators (0012) work only on the last
touched control: move a knob, then Automation > Modulate. They asked for
modulators under Add > Kalibre in the device list, where they can see them,
add new ones and change their kind, as in Cubase, Ableton and Bitwig; and
for a way to **print** a modulator into an automation line over the
chosen clip.

## Decision

- **Add > Kalibre > Modulators**: LFO, ADSR Envelope, ADR Envelope,
  Envelope Follower, Wavetable. One is added to the track with nothing to
  move yet, at the left of the device rack, where modulators were already
  shown.
- Each modulator's panel, top to bottom:
  - **its kind** (the name, ▾): a menu of the five kinds, its targets and
    settings kept when it changes; On, Print to Automation and Remove;
  - **⏻**, on and off; **×**, remove;
  - **what it moves**, each named with its plug-in ("Kalibre Synth:
    Cutoff"): a click adds the last touched control, or any control of the
    track's plug-ins (a submenu each), and lists those to let go of;
  - its shape, the Shape button where it has one, and **Print**;
  - its four knobs two by two, each under its name (the musician asked:
    four in a row were small and cut their names short).
- **Print to Automation** plays the modulator through the chosen clip's
  span (this track's chosen clips, else any track's) off the audio thread,
  exactly as the engine would (`modulation::played`: synced LFOs by the
  song's position, envelopes started by the track's own notes as
  `playback::compile` makes them, steps of 4 ms, finer than the engine's
  blocks), and writes it into a lane for each target
  (`modulation::print`). Inside the span the lane is its own value, or
  where the control sat, moved by the modulator; outside it, unchanged. The
  line is thinned where it's straight (within 0.002), so a square wave is
  its corners. The modulator is then **switched off**, so it isn't heard
  twice; ⏻ turns it on again. One undo step takes it all back.
- An **Envelope Follower** isn't printed: it follows sound as it's played,
  which a span of the song doesn't have until it's rendered. Its Print is
  greyed and says why.
- A modulator switched off, removed or printed **lets go** of its controls:
  each goes back where it sat (`Engine::sync`), not where the last block
  left it. Before, a removed LFO left its control wherever it happened to be.
- `Modulator::on` is saved with the song (true when missing, so older songs
  play as before).
- The Automation menu's **Modulate (the last touched control)** stays, as a
  quick way.

## Consequences

Tested first (they failed without it): a synced saw played through four
beats climbs with the song; an envelope rises with a note and falls after
it; a square printed over a clip writes a lane that is 1 and 0 a beat each,
untouched outside the clip, the modulator off; printing over automation
already there moves that automation; a follower changes nothing. In the
app: added with no target, a control added once, the kind changed with its
targets kept, each an undo step; printed over the chosen clip, nothing
printed with no clip chosen, the control back where it sat, one undo
bringing it all back; the rack shows the kind, the targets by plug-in, ⏻
and Print.

Not yet tried on the Mac with third-party plug-ins. A follower could be
printed by rendering the track first; not done.
