# Kalibre's drawn menus (`kf::ui::DrawnMenu`)

**In one sentence:** on Windows and Linux, every menu Kalibre opens (a right-click, a choice box's list, the menu bar's menus there) is drawn by Kalibre itself in a pop-up window of its own, behaving as JUCE's menus did.

**Status:** Kalibre's own, the default on Windows and Linux since 15 December 2026; the Mac keeps the Mac's own menus (`MenusMac.mm`).
**Code:** `Source/Framework/DrawnMenu.h/.cpp`; the look in `Source/App/Theme.*` (`Look`'s menu calls, `Source/Framework/Controls.*`); the bridge in `Source/App/UiJuce.cpp` · **Tests:** `Tests/App/TestDrawnMenus.cpp` · **Decision:** 0199 (stage 6, layer 5)

## What it does

A menu is described once, as a `kf::ui::Menu` (its items, ticks, greyed
items, headings, separators, submenus, the keys shown beside items) with a
`MenuShape` for a choice box's list. Until now, off the Mac, JUCE's
`PopupMenu` showed it. `DrawnMenu` shows it instead, rule for rule as
JUCE's `PopupMenu` does with Kalibre's look:

- **Where it opens:** below the area it's for, or above when there's no
  room; at a point; kept on the screen; beside the screen's edges as JUCE
  puts it.
- **Its size:** each item as tall and wide as the look says (JUCE's
  `getIdealPopupMenuItemSize`), the keys' words beside, columns, and a
  long menu scrolled, with the wheel or the arrows at its ends.
- **A choice box's list:** as wide as the box, one column, the chosen item
  over the box and lit, scrolled to it in a long list.
- **The keys:** Up and Down skip what can't be chosen and go round, Right
  opens a submenu and Left leaves it, Return and Space choose, Escape
  closes.
- **The pointer:** the item under it lit (a greyed one not); a submenu
  opens after a moment on its item, and stays while the pointer heads for
  it; a click chooses.
- **Going:** a press off it closes it, answering 0. Pressing on what opens
  it, dragging to an item and letting go chooses it. Let go at once and it
  stays open.
- **The answer:** posted after the menu has gone, then the item's action,
  in JUCE's order.

One menu is open at a time: opening another closes the first, answering 0,
as the Mac's own do (JUCE's would leave both).

## How to use it

Nothing in Kalibre calls it directly: `uikf::show (menu, answer)` and a
choice box's `showPopup` reach it through the bridge when it's the
default. For tests and tools:

```cpp
kf::ui::DrawnMenu::show (menu, options, [] (int chosen) { … });   // 0: closed without a choice
kf::ui::DrawnMenu::isOpen();        // shown, or chosen and not yet answered
kf::ui::DrawnMenu::dismissAll();    // closed, answering 0
kf::ui::DrawnMenu::frameOf (0);     // the top menu's window, on the screen
kf::ui::DrawnMenu::itemsOf (0);     // each item's place in it
```

`DrawnMenu::System` is what it needs of the world (the screens, the time,
which app is in front, the pointer): the bridge fills it in, tests can
stand in for it. Its `watchOthers` hook is on only while a menu is open,
so JUCE's windows tell it of a press elsewhere.

## Threads

The message thread only. Nothing here touches the audio thread.

## Each system

- **Windows:** its window never takes the keys or comes to the front
  (`WS_EX_NOACTIVATE`, `MA_NOACTIVATE`); the keys reach it from the window
  that has them.
- **Linux:** an override-redirect window shown without the focus. With no
  X server to reach, JUCE's menus are used instead.
- **The Mac:** the Mac's own menus by default. The drawn one only with
  `KALIBRE_DRAWN_MENUS=on`, for the tests and for comparing.

## Switches and settings

| Switch | What it does |
| --- | --- |
| `KALIBRE_JUCE_MENUS=on` (or `KALIBRE_OWN_MENUS=off`) | JUCE's `PopupMenu` everywhere, as before |
| `KALIBRE_DRAWN_MENUS=on` | the drawn menu on the Mac too, in place of the Mac's own |

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A menu opens and shuts at once | Kalibre isn't the app in front: drawn menus, like JUCE's, close when another app is | Click Kalibre's window first; `KALIBRE_JUCE_MENUS=on` to compare |
| A menu appears on the wrong screen, or scaled oddly | Mixed screen scales on Windows, or HiDPI on Linux, not yet tried by hand | `KALIBRE_JUCE_MENUS=on`, and say where it opened |
| Typing goes to the menu's window rather than the song | The window took the keys (it shouldn't) | `KALIBRE_JUCE_MENUS=on`; report the system and window manager |

Look for `DrawnMenu::show`, `Level` and `pointerEvent` in a crash report
from inside it.

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Where it opens and every item's place: three menus (mixed, 60 items, 400 items) in seven places each, and beside a JUCE component | "…drawn menu is laid out as JUCE's PopupMenu…" (22 placements, each window and item to the point; failed with the flip-above rule taken out) | passes | passes |
| A choice box's list: as wide, the chosen item over the box, lit, scrolled to it | "a list's menu (a combo box's) drawn by Kalibre is JUCE's…" (7 lists, near each edge; failed with the chosen item not placed); the combo box's own test with `KALIBRE_DRAWN_MENUS=on` | passes | passes |
| The keys | "the keys in Kalibre's drawn menu are JUCE's…" (5 sequences, every step and answer; failed with greyed items not skipped) | passes | passes |
| The pointer, submenus, the wheel | "the pointer in Kalibre's drawn menu is JUCE's…" (10 steps; the wheel against JUCE live, 4 notches; the pointer against JUCE's written rules here, the screen locked, live on CI) | passes | passes |
| Going: a press off it, Escape, press-drag-let go | "Kalibre's drawn menu goes as JUCE's…" (from a JUCE opener and from a view of Kalibre's own) | passes | passes |
| Drawn with Kalibre's look | "…drawn as JUCE's with Kalibre's look…" (each item's pixels: 0 apart but the item with keys' words, 90, a pixel or two apart; failed with no tick) | passes | passes, but for the keys' words |
| As on a real screen: a click in a submenu, let go off it, closed when Kalibre isn't in front | "with the pointer over Kalibre's drawn menu and Kalibre in front…" | passes | passes |
| The keys' words squeezed to fit | by eye | 95% wide | a pixel or two apart: Kalibre's canvas can't squeeze words |
| The scroll arrows' band | by eye | fades to nothing | flat, partly see-through |
| In JUCE's windows (`KALIBRE_JUCE_WINDOWS=on` only) | by hand | a click off it is swallowed | it reaches what's under it; keys there don't reach the menu |

## Measures

KalibreBench's `ui.menu` (shown, drawn once, closed), on the musician's
Mac, a Debug build, 15 December 2026: the drawn menu 11.2 ms, JUCE's
17.0 ms, the Mac's own 47.7 ms.

## History

- 15 December 2026: made (0199 layer 5), the default on Windows and Linux;
  the combo box's test and `ui.menu` taught to drive it.
