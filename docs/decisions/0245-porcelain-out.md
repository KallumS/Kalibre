# 0245. Porcelain out, making twenty themes

## Context

The musician (28 December): twenty-one is an odd number of themes, so Porcelain
goes, in Kalibre and every other repository that has the themes. Nobody was
using it.

## Decision

- **Porcelain is gone.** A Kalibre set to it opens in Midnight Yellow.
- **Silver Lagoon, the last, takes its place in the list** (the fifth). The
  scripts in REAPER, and a Kalibre before 1.1.0, keep the theme chosen by its
  place: taken out plainly, the fifteen after it would each have turned into
  the next. This way every other theme keeps its place.
- **A script set to the twenty-first theme is set to the fifth**, which is
  Silver Lagoon still. Kalibre keeps the name (0243), so it needs nothing.
- The same twenty in the family's scripts, Kalibre Player and KalibreOS.

## Consequences

- 0243 is amended. Five themes are light now.
- A Kalibre from before 1.1.0 set to Porcelain by its place opens in Silver
  Lagoon, which is light too.
- Tested: twenty, no Porcelain, the places; every script's table held to
  Kalibre's; Silver Lagoon kept as the twenty-first in each Lua script.
