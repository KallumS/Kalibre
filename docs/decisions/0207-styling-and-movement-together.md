# 0207. Styling and movement together, a panel at a time

Status: accepted (22 December). The browser first; the musician likes it ("I
like the animations"), so the other panels follow, one at a time.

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

## Seen on the way

- The text size changed the words in the browser's lists but not the height of
  their rows until Kalibre was opened again, so at 150% and 200% words were
  cut. The rows change with it now.
- A small triangle halfway through turning looks as if it points backwards, so
  the headings have a chevron.

- The word in an empty search box kept the theme Kalibre was opened in.

## Proved by

"browser (0207)" (five tests: halfway it's between, at the end it's the same
picture to the pixel as with no movement and no frames are asked for; turned
off, it's there at once; in every theme a tab's words are 7:1 on both grounds;
rows as tall as the text size wants; the theme changed while it's open, it's
the same picture as one opened in that theme) and "motion (0207)" (two, the core's).
