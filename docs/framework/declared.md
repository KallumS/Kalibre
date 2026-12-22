# Panels that say what they show (`kf::ui::Declared`)

**In one sentence:** a panel says, in one place, everything it holds as things
are now, and the framework makes the screen match, changing only what differs.

**Status:** Kalibre's own; in use: the settings windows (Studio, Keys, Library
Folders, the Plug-in Manager, the Articulation Manager), the browser and its Sounds tab, the mixer's
strips, and the device rack (the buttons over a device, the modulators, the Note Splitter).
**Code:** `Source/Framework/Declared.*`, the theme's controls for it
`Source/App/Parts.*` · **Tests:** `Tests/Framework/TestDeclared.cpp`,
`Tests/App/TestDeclared.cpp` · **Decision:** 0209

## What it does

Before, a panel made each control, placed it in one function, filled it in
another, read them all back in a third, and drew its words in a fourth. A thing
added meant four places to change, and one forgotten was a fault: the Studio
window forgot a port that was unplugged whenever anything else was clicked,
because it read every list back at once.

A `Declared` panel has one function, `shows()`, that gives the whole panel as it
should be now. `update()` asks it and compares it with what's there:

- a control said for the first time is made; one still said is kept, with its
  keys, its caret and its open list; one no longer said goes;
- a control is told only what's changed of it, so nothing's drawn again that
  looks the same;
- everything is placed from the same words, in columns and rows.

It's for panels made of controls. What's drawn by hand (the arrangement, the piano
roll) stays a view of its own, and goes in a panel with `held`.

## How to use it

```cpp
class Metronome : public kf::ui::Declared
{
public:
    Metronome (Settings& s) : s (s) { update(); }          // once, at the constructor's end
private:
    kf::ui::Part shows() override
    {
        using namespace kal::parts;
        return column ({ tick ({ "Click", "Hear the beat.", s.on, true, [this] (bool on) { s.on = on; } }).high (24),
                         when (s.on, row ({ small ("Level").wide (70), choice (levels()).rest() }).high (24)),
                         held (picture).rest() });
    }
    Settings& s;
};
```

- **`column`**, **`row`**: parts one under another, or side by side. **`gap (n)`**,
  **`space()`** (what's left, empty), **`when (so, part)`** (left out if not),
  **`held (view)`** (a view the panel keeps itself: a list, something drawn; hidden while
  it isn't said, and still the panel's), **`over`** (each in the same place, the last in front).
- **How big**: `high (n)`, `wide (n)`, `ownWidth()` (what its words need),
  `rest()` (a share of what's left; `rest (n)`: no more than n), `shared()` (in a row: a
  share by how wide its own words are), `inset (x, y)`
  (smaller than its place on each side). Across a row or column, a part fills it unless said.
- **The theme's controls** (`Parts.h`): `words`, `small`, `heading`, `tick`,
  `choice`, `field` (a box to type in), `button`, `knob` (a slider too). `centred`: one in
  the middle of its place.
- **What's called** when a control is used is said with it, and the panel is brought up to
  date after it: change the setting, and that's all. When something else
  changes (a timer, a message), call `update()`.
- **`named ("…")`**: which one it is. A control without a name is known by its kind and
  its order (the second tick of this column), so one that others of its kind come and go before
  needs a name; `find` and `findAs` give the view by it. Two of one name is a mistake (an assert).
- **How big it asks to be**: `heightAsked()`, `widthAsked()`, once brought up to date (the rack's
  panels are never narrower than their buttons).
- **A control of a new kind**: a struct of what it's told, with `make`, `join`,
  `bring` and `width` (`Declared.h`, above `Link`).

A box being typed in is left alone until its words are done, unless what's said of it
changes. A control taken away calls nothing more.

## Threads

The message thread's, as every view.

## Each system

The same on all three.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A control shows the old value | What it shows changed without a handler, and nobody called `update()` | Call it where that changes |
| A box loses what's being typed, or a list its place, when something else appears | It was taken for another: no name, and one of its kind came before it | Give it `named` |
| Many panels made at once are slow | Each is brought up to date before it has a size, and again when it's placed | Wait for the size, as the mixer's strips do |
| A tick jumps back when clicked | Its handler didn't change what `shows()` reads | Change the setting itself in the handler |
| A part has no size | In a column it was never told how `high`, in a row how `wide` | Say it, or `rest()` |
| A panel busy when nothing happens | `update()` called by something that `shows()` itself sets off | It stops after four goes; find the call |

## Parity with JUCE

JUCE has nothing like it. Each panel is held to how it was: the same picture, to the
pixel, before and after it's changed, in two themes and at two text sizes (0209), and
its tests.

## Measures

A panel of 200 controls brought up to date with nothing changed: 1.1 ms, debug
build ("how long a panel of two hundred controls takes" holds it to a frame).

## History

- 22 December 2026, 0209: begun, with the five settings windows; then the browser and its
  Sounds tab (`over`, `shared`, buttons one on at a time), and the mixer's strips (`knob`),
  and the device rack's panels (`widthAsked`; a button with a picture is said as any other).
