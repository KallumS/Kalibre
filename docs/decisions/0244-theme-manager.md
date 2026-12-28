# 0244. The Theme Manager, and themes of one's own

## Context

The musician (28 December): a Theme Creator to pick the colours of a whole new
theme (backgrounds, accents and others), and it and every theme found under
Theme Manager in the View menu.

## Decision

- **View > Theme Manager…** in place of the Themes submenu: a window of its own, as other
  settings have (0002 amended). Every theme is a small picture of Kalibre in its colours;
  a click or an arrow key uses it. The one in use has a ring and a tick.
- **New Theme…** begins with the theme in use. Fifteen colours can be picked, on a square and a hue
  strip, or typed as `#RRGGBB`: Window, Editors, Menus, Lines, Buttons, Highlight,
  Text, Second Text, Warning Text, Playhead, Recording, Audio Armed, MIDI Armed, Meters and
  Loud Meters. The preview follows the drag; all of Kalibre follows when it's let go.
- **Whatever is picked can be read** (0023): the fifteen are what was asked for, kept as asked;
  what's drawn is `theme::made` of them, where grounds move until words can be 7:1 on them, and
  then words and buttons do. Whether a theme is light or dark is told from its window's colour.
- **Edit… and Delete… for one's own only.** Kalibre's stay as they are.
- **A file for each**, plain text, in the `Themes` folder beside Kalibre's settings
  (`themefiles`). One copied there from another computer is in the list when Kalibre is next opened.
- **Names are never shared**: a taken one gets the next number.
- Closing the window with changes asks **Save theme?** Quitting Kalibre keeps what was being made.

## Consequences

- One's own are palettes like the others, after Kalibre's (`theme::palettes`), so every device and
  DAW Battle Pass follow them with nothing added. Outside Kalibre, in REAPER, the scripts have
  Kalibre's twenty-one only.
- Text boxes' words now follow Text Size.
- Two hundred of one's own at most.
- Tested (`Tests/App/TestThemeManager.cpp`): two thousand themes of random colours, every word 7:1;
  made, saved, renamed, cancelled and deleted; files read back, broken ones left out; nothing cut
  off at the smallest size or at 150% text; and in Kalibre's own window, quitting in the middle.

![The Theme Creator](../guide/theme-creator.png)
