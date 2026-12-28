# 0243. Twenty-one themes, each unlike the others

**Amended by [0245](0245-porcelain-out.md)**: Porcelain is gone, so there are twenty.

## Context

The musician (28 December) didn't like 0238's four themes: out with them, and
ten more in their place. Then: a good variety between them all, different
enough from each other to be unique, the earlier ones too, with shades varied
where too many were white, black or grey.

## Decision

- **Charcoal Pink, Olive Orchid, Bronze Teal and Sandstone Jade are gone.**
  Anyone using one goes back to Midnight Yellow.
- **Ten new ones, at the end of the list:**

| Theme | Ground | On (the accent) |
| --- | --- | --- |
| Pebble Lemon | khaki, dark words | lemon |
| Graphite Tangerine | warm charcoal | orange |
| Gunmetal Blue | muted indigo | blue |
| Slate Mint | grey-green | mint |
| Ink Azure | near-black navy | azure |
| Chalk Apricot | peach, dark words | apricot |
| Concrete Green | sage, dark words | green |
| Steel Turquoise | steel blue | turquoise |
| Linen Meadow | cream, dark words, blue buttons | green |
| Silver Lagoon | pale blue, dark words | blue |

- **Drawn, not only made from a hue** (`Drawn` in `Theme.cpp`): each of the ten
  gives its main colours itself, then every word is moved until it reads at 7:1,
  as in the others.
- **The ten from 0132 are further apart too**: stronger or deeper grounds, and a
  colour of button for each theme (`Spec::control`), where all had the same grey.
  Porcelain's accent is pink. Midnight Yellow, the first, which everything is drawn in, is unchanged.
- **The theme chosen is kept by its name** (`paletteKept`), not only by its place, so a
  list that changes can't turn one theme into another. The place is still kept
  for a Kalibre before 1.1.0.
- **The family's scripts have the same twenty-one** for REAPER (0210), each in its own repository.

## Consequences

- 0238 is superseded.
- Measured, not only looked at: by CIE Lab, every two themes' grounds are at least 8 apart,
  and ground, buttons and accent together at least 55 (the closest two, 60).
- ScaleView and Instant Virtual Instrument have no Theme menu of their own in REAPER (0210);
  in Kalibre they follow the theme as every device does.
- In REAPER, a see-through wash over notes (Midular, MIDI Production Center, AutoCC) is a different shade
  from Kalibre's, more so in these stronger colours: the script turns it before it's laid on, Kalibre after (0210).
- Tested: twenty-one, every word 7:1, how far apart; the choice kept by its name; every
  script's own table held to Kalibre's, colour for colour ("devices (0243)").

![Every theme, the arrangement and the piano roll in each](../guide/themes.png)
