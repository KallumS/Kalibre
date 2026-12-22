# 0207. Styling and movement together, a panel at a time

Status: accepted (22 December). The browser first; the musician likes it ("I
like the animations"), so the other panels followed the same day.

## Context

With Kalibre's own framework done, the musician chose what to build on it (21
December), second of four: "Add styling and animations together, tried on one
panel first". Until now each view chose its own spaces and corners, and
everything changed in one jump: a tab's highlight was here, then there.

## Decision

- **The browser first**: it has tabs, lists, buttons, headings that fold and a
  search box, so most of what the other panels need is tried in it.
- **How a panel's set out is in one place**, `theme::style` in `Theme.h`:
  spaces, corners, and how long things take. The colours are still the
  theme's; none is new.
- **Movement says what happened**, and never makes anyone wait. The longest is
  a fifth of a second; a click acts at once, whatever's still moving.
  - The tabs are names on one strip, and the accent slides from one to the
    next; the page comes in from that side.
  - A heading's chevron turns, and what it had folded away comes in under it.
  - A row's highlight, and a button's colour, pass from one to the next.
- **The system's Reduce Motion is followed**: everything's there at once.
- **Nothing runs while nothing moves**, and playing isn't touched: it's all
  the window's drawing, on the frames it draws anyway.
- **A panel at a time**: a view is drawn the new way only when it's lively
  (`View::setLively`). Every other panel is as it was.
- The pointer now shows which row it's over in the browser's lists. It didn't
  before.

## The rest of Kalibre

The musician asked for (22 December) "small animations for things like adding/
deleting midi notes, scanning a waveform, applying retrospective record, adding
a track/ deleting a track, opening and closing folders", then "adding or removing
devices, favouriting something in the browser, and clicking any of the buttons
such as play, record, solo, et cetera". The same rules, and:

- **The edit is made first**, as it always was; what's drawn catches up. A second
  edit on the way goes on from where things are.
- Notes copied by dragging are simply there: they were seen being dragged.
- A waveform is drawn along its clip only the first time its file is read.
- Opening another song, or another clip or track, moves nothing in it.
- With 4,000 rows or more the arrangement changes at once.
- **A plug-in's own window can't be faded** (it's the plug-in's), so in the rack
  it slides with its panel, and Kalibre's part of a new one fades in.
- A button lights from its middle outwards; armed for audio and MIDI both, in
  both colours.

## Inside the devices

Asked for the same day: "Can we extend the Kalibre DAW animations to also
function inside Kalibre's devices?"

- A script (JSFX or Lua) draws its whole window each frame and says nothing of
  what changed. So **no script is changed**: Kalibre keeps the picture from
  before a click and lets it pass into the next, 160 ms (`theme::Passing`).
  A drag stops it at once, so drawing with the mouse follows the hand.
- That's not in the scripts, so the same scripts elsewhere (REAPER) don't have it.
- Instant Virtual Instrument draws its own buttons: they pass from colour to
  colour, lit from the middle, as Kalibre's do.
- Devices made of Kalibre's own buttons had it from the main window already.
- Another maker's plug-in is left alone.

## Everything that comes and goes

The musician, the same evening: "Can we add animations when adding or removing
notes in the drum sequencer and euclidean sequencer? Basically, everything that
gets added or removed in Kalibre should be animated".

- One way for all of them, `theme::Comings`: told what's there now, each known by
  a key, it finds what's new and what's gone. Nothing that edits the song knows
  of it, so Undo, an agent and a script move as a click does.
- A clip that's come into a place another left (a split, Glue, a take's clip
  where it was seen being recorded) is simply there, as is a copy dragged.
- A line (automation, tempo) passes from the one it was to the one it is; while
  it's dragged, drawn or written as it plays, it's where it's put.
- Past 4,000 clips, or 200 come and gone at once, they're there at once.
- **Not moved**: showing and hiding the browser and the lower zone (each frame
  would lay out everything again, plug-ins' own windows with it), and values
  drawn by hand in a controller lane, which follow the hand.

## What's playing, lighter

"When a track is playing and the playhead moves over a midi note or sample, the
midi note or sample should get a little lighter, similar to those scrolling piano
videos on Youtube".

- **A thing of the song's time alone** (`theme::Playing`): lit from its start to
  its end, gone a quarter of a second after. So it's right after a jump or a
  loop, and at any frame rate.
- **Only what's heard**: nothing muted, in a muted folder or left out by a Solo
  (`playback::silentTracks`, the engine's own rule).
- Lighter by up to half way to white, so its name is still 7:1 on it in every
  theme; in a light theme the arrangement's notes stay dark and the light's
  round them.
- The arrangement draws again only what's lit, as that changes.
- With Reduce Motion on it's lit while the playhead's on it, with no fade.
- Not in Notation or the Sample Editor, which show the playhead itself.

## Seen on the way

- Midular, the one script that never says `gfx_ext_retina`, was given a sharp
  screen's own pixels and drew itself at half its size. Such a script draws in
  points now, as in REAPER, and is shown larger (a little softer than the rest,
  until Midular itself asks for the pixels). Every script device is checked at
  both kinds of screen. The Drum Machine's steps were a fixed width.
- The text size changed the words in the browser's lists but not the height of
  their rows until Kalibre was opened again, so at 150% and 200% words were
  cut. The rows change with it now.
- A small triangle halfway through turning looks as if it points backwards, so
  the headings have a chevron.

- The word in an empty search box kept the theme Kalibre was opened in.
- The settings windows' lists kept their rows' height as the text grew, too.
- The rack scrolled to a new device by where it was on its way, not where it was
  going; and the rest jumped as it scrolled.

## Proved by

"browser (0207)" (five tests: halfway it's between, at the end it's the same
picture to the pixel as with no movement and no frames are asked for; turned
off, it's there at once; in every theme a tab's words are 7:1 on both grounds;
rows as tall as the text size wants; the theme changed while it's open, it's
the same picture as one opened in that theme) and "motion (0207)" (two, the core's).
"devices (0207)": a click in four devices and the Drum Machine, halfway, at the end,
and with no movement; a drag.
Then "lower zone", "piano roll", "arrangement", "retrospective record", "device
rack", "transport" and "buttons (0207)", the same way, and one that a song of 400
tracks and a clip of 100,000 notes are changed about as fast with movement as without.
"drums and steps", "Euclidean", "coming and going" (five) and "playing (0207)"
(four, one of them the time it takes), and the core's "motion (0207): a list's
rows" and "playback (0207)", which tracks aren't heard.
