# 0205. Every device in the theme's own colours; no line under a chosen button

## Context

The musician asked (22 December 2026): "Can we make it so Kalibre native
devices follow the currently selected theme within Kalibre? Could we also
remove the underline from selected buttons within the devices".

The devices had followed the theme since 0198, or were meant to. Looked at
in every theme, four things fell short:

- **Instant Virtual Instrument and ScaleView** drew in Kalibre's first
  theme's colours whatever the theme: 0198 took every C++ device to draw with
  the theme's, but these two were plug-ins with colours of their own then.
- **The scripts' accent was washed out.** 0198 turns their yellow to the
  accent's hue at yellow's brightness, which is nearly white's: Crimson
  Night's coral came out a pale pink, Cobalt Flare's orange cream. In
  Porcelain, the light theme, it came out nearly black.
- The names of a script's sliders (over its window) kept the colour of the
  theme it was opened in.
- A device in a window of its own wasn't told of a new theme.

The line: a dark bar under a chosen button's word, there so that "chosen"
isn't told by colour alone. Kalibre's own buttons lost theirs in November.

## Decision

- Instant Virtual Instrument's and ScaleView's colours are the theme's
  (`theme::`), read as they're drawn. In Kalibre's first theme each is the
  colour it was. ScaleView's highlight stays the one chosen in its menu; the
  ring round a held note is the accent, or the words' colour where the accent
  is too close to a light ground to see (under 3:1).
- `theme::deviceColour` makes the scripts' yellows and oranges **no brighter
  than the theme's accent**, so a chosen button is the accent itself in every
  dark theme. In a light theme, where a script's words on it come out light,
  they're no darker than a clear blue is (a luminance of 0.13).
- `MainView` tells the devices in windows of their own of a new theme too.
- **DAW Battle Pass** (0111) follows the theme too, open or not. Its golds and
  oranges mean something (a coin, Legendary, the season's track), and turning
  every yellow-to-orange to the accent made coins lilac in Obsidian and every
  rarity from Legendary down harder to tell. So it's drawn with
  `theme::deviceColourKeepingGolds` (`LuaToolSpec::keepsGolds`): only
  Kalibre's yellow itself, and its shades, is the theme's accent. In a light
  theme a kept gold is no darker than a luminance of 0.13, or a coin was
  nearly black.
- **No line under a chosen button** in any device: Instant Virtual
  Instrument's, and fifteen of the family's scripts'. Reese Basser's chosen
  tab and segments lose the bar along their foot; MIDI Production Center's
  chosen tab, which was told by its bar more than its grey, is red as its
  chosen buttons are.
- The scripts were copied unchanged until now. **Only Kalibre's copies are
  changed**, not the family's own repositories. Each change is written in
  `Engines/engines.json` ("edits": what it was, what it is, why), and
  `tools/update_engines.py` makes it again whenever a script is brought up to
  date, or says LOOK when what it changes has moved on.

## Consequences

- What's chosen is told by colour alone in the devices, as in the rest of
  Kalibre: the musician's choice. A screen reader still hears it.
- Reese Basser's teal, MIDI Production Center's red and the other colours
  that aren't Kalibre's yellow keep their hue in every theme, as 0198 chose.
- Tests (`Tests/App/TestFamilyDevices.cpp`), each failing first: "devices
  (0205): no line under a chosen button..." (every device's picture looked
  over for one, in a dark theme and a light one), "devices (0205): every
  change Kalibre makes to its copies...", "themes (0205): ..." (four).
  And `Tests/App/TestBattlePass.cpp`, "battle pass (0205): it follows the
  theme while it's open...": three pages in all eleven themes.
