# 0144. Plug-in pictures held in memory only while they're shown

## Context

Asked (28 November): are the plug-in pictures kept in memory when their
heading is folded and the names hidden? They were read from disk only when a
row was drawn, so a folded heading never read any; but once drawn, up to 40
stayed in memory (about 25 MB at most) after the heading was folded, the list
searched, another tab chosen or the browser shut.

## Decision

- Whenever what the Plug-ins tab shows changes (a heading folded or opened, a
  search, Pictures switched, the list of plug-ins changed, a picture taken),
  every picture held is let go of (`pictures::letGo`); the ones still shown
  are read again as they're drawn, which takes a moment for a small PNG
  (0143).
- Another tab chosen, or the browser shut: none held.
- While scrolling, at most 12 are held (the browser shows about six at once),
  the least lately drawn let go of first: about 8 MB at most.

## Consequences

- A picture scrolled back into view after more than 12 others is read again.
- Tested: one shown is held; its heading folded, none, and drawing the folded
  list reads none; opened and drawn, one again; another tab or the browser
  shut, none.
