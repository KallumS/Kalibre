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
