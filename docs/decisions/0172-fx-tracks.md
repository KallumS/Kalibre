# 0172. FX tracks: effects on the whole mix while a clip lasts

## Context

Asked (9 December): a new kind of track, an FX track, whose clips on the
timeline play all of its effect devices on the master for as long as each
clip lasts, the clips able to crossfade.

## Decision

- **A kind of track**, `TrackKind::Fx` (saved as "fx"), added from **Track >
  Add FX Track** and the arrangement's menus. It takes audio effects only
  (`edit::addDevice`, the Controller says why); nothing records, is routed
  or is sent into it; it can't be frozen (it plays the mix as it goes), and
  freezing when busy (0167) passes it by.
- **Its clips are stretches of time.** They're empty clips (double-click
  the lane, as for a MIDI clip), drawn with the track's effects' names, and
  play nothing (`playback::compile`). A clip chosen shows the Devices tab,
  its track's effects, not the piano roll. Their fades are the audio clip's
  (`AudioData::fadeIn`, `fadeOut`, seconds), dragged at the clip's top
  corners and drawn the same way (0030).
- **On the master bus, in series, before the master's own effects**, in
  the song's order: what goes to the master goes into the first FX track,
  out of the last into the master's first effect. Stacked, two effects
  overlap as both; in series an effect fading out passes through the one
  fading in, a smooth hand-over.
- **Two nodes each** (`FxGate`, `FxBlend` in TrackProcessors.h). The gate
  passes the sound to the track's effects and, on a third channel, says
  how much of the effect is heard at each sample (`fxtracks::amountAt`).
  The blend gets the wet sound (after the track's fader), the dry and the
  amount on separate inputs, so the graph's delay compensation (0078)
  lines all three up: an effect's latency never smears the crossfade.
  `out = dry × (1 − a) + wet × a`, in doubles, rounded once (0081); where
  `a` is 0 the dry sound passes exactly as it came.
- **How much**: inside a clip, all of it; over a fade, a quarter sine (as
  fades are drawn); clips that overlap on one track add up to all of it at
  most, so a clip fading out as the next fades in keeps the effect on. A
  clip without fades eases in and out over 3 ms, so its edges don't click.
  Muted clips count for nothing.
- **The fader** sets how loud the effects are, and its meter shows them;
  **mute** switches them off (the mix as it was). Soloing another track
  leaves the FX track heard (as a return is), or its effects'
  part would drop out under the soloed sound.
- The gate reads its clips for the sound passing: `automationDelay`, set
  from the graph's latency into it (0096), as the faders' and plug-ins'.
- **Surround**: the effects take the front two channels, as a bus's
  plug-ins do (0040); the rest pass to the master.
- Agents: `create_track` with `kind` "fx"; Lua: `kind == "fx"`.

## Consequences

Tested: `Tests/TestFxTracks.cpp` (how much of the effect, fades, overlaps,
muted clips, nothing played, effects only); `TestOrchestra.cpp` renders a
tone through an FX track 12 dB down: with no clip, muted, or its clip
muted, the mix is the same sample for sample; inside the clip 12 dB down,
outside as it was; half way into a fade, as the sine says; with an effect
480 samples late, the same; two FX tracks in series; a track routed to an
FX track goes to the master. `TestTools.cpp`: added from the menu, a clip
by double-clicking, its fades dragged. Render 64.

Not done: each clip with its own settings of the effects (a clip is the
track's effects, on or off); a send-style FX track, whose effect rings on
after its clip ends (here the effect's tail ends with the clip, or fades
with it). Amended (0173): the musician wants the effect to end with the
clip, and each clip to have its own automation of the track's effects.
