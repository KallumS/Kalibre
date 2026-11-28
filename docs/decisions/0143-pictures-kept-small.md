# 0143. Plug-in pictures kept only as big as the browser shows them

## Context

Asked (28 November): the plug-in pictures (0138) don't need to be large or
high resolution, only big and good enough to be shown in the browser. They
were kept up to 1600 pixels wide, read back smaller for the browser each time.

## Decision

- A picture is kept at most **600 by 280 pixels**, its shape kept
  (`pictures::widest`, `tallest`): the browser shows it four rows tall and
  about as wide as the browser, and this is that at twice the screen's
  resolution, so it's as sharp on a Retina screen as it can be shown. Still a
  PNG, so plug-ins' words and lines stay crisp.
- A picture taken before is written again at that size the first time the
  browser shows it, once.

## Consequences

- A picture is a tenth or less of what it was on disk (under 100 KB), quicker
  to read and lighter in memory.
- A browser made much wider than usual shows a picture no bigger than 600 by
  280 pixels (300 by 140 points on a Retina screen); it isn't stretched.
- Tested: kept at 560 by 280 from a 2400 by 1200 grab, under 100 KB; a 1600 by
  1000 one from before written again at 448 by 280 when first shown.
