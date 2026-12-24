# Things that move (`kf::ui::Motion`)

**In one sentence:** a button's colour, a tab's highlight or a page passes
from one place to the next over a moment, so the eye follows what changed.

**Status:** Kalibre's own; JUCE's way (`ComponentAnimator`) was never used.
**Code:** `Source/Framework/Motion.*` · **Tests:** `Tests/Framework/TestUi.cpp` ("motion (0207)"), `Tests/App/TestLively.cpp` · **Decision:** [0207](../decisions/0207-styling-and-movement-together.md)

## What it does

A `Motion` is one number, belonging to a view, that goes to where it's told
over a moment. The view draws from it: how far along a colour is, how far a
page still has to come. It runs on the frames of the window showing the view,
so nothing runs while nothing moves.

A view, and everything in it, is drawn the new way when it's **lively**
(`View::setLively`). The main window and the settings windows are; a view on its
own, as in a test, isn't. In a lively view:

- a `Button` fades between resting, under the pointer, held and on
  (`Button::shown()`); one that's `flat` has no ground of its own (a tab);
- a `ListBox` told `rowsChanged()` slides each row to its new place and fades in
  a new one, if its model says which row is which (`ListBoxModel::rowKey`; 0:
  it doesn't). Told `updateContent()`, as before, everything's there at once;
- a `ListBox` passes its highlight from row to row (`overness`,
  `chosenness`), and rows that have just come fade in (`rowsArrive`).

In the app, on top of it:

| What moves | Where |
| --- | --- |
| Tabs' strip and sliding highlight, a page coming in | `theme::Tabs`, `theme::Page` (`Source/App/Lively.*`) |
| A folding heading's chevron, a favourite's star | `theme::Folding`, `theme::Starring` (`Theme.h`) |
| Anything known by a key, one that's come growing in and one gone shrinking out: `theme::Comings` (`Lively.h`; `theme::Cells` for cells known by a number) | Drum hits, steps, Euclidean hits (`PatternEditors`); clips, markers, sections, chords, points, warp markers (`Arrange::comeAndGo`); controller lanes (`CcLanes`); articulations (`PianoRoll`) |
| What the playhead's on, lighter: `theme::Playing` | `PianoRoll`, `PatternEditors`, `Arrange::followLit` |
| A list's rows, by their keys: `ListBox::rowsChanged` | The browser, the Plug-in and Articulation Managers, the sound folders |
| Mixer strips, and a strip's sends | `Mixer`: `slide`, `placeStrips`; `ChannelStrip`: `sendsOpen` |
| Notes added and deleted, and captured ones one after another | `PianoRoll`: `come`, `go`, `arrived` |
| Tracks, folders, takes and lanes opening out and closing up | `Arrange`: `rowsMove`, `openAndClose` |
| A waveform the first time it's read, a captured clip | `Arrange`: `drawingIn`, `capturedComes` |
| Devices sliding along the rack, a new one fading in | `DeviceRack`: `slide`, `layoutStrip` |
| A click in a device that draws itself: from its last picture to this one | `theme::Passing` (`Lively.*`), in `JsfxView`, `GfxTool`, `LuaTool`, `ScaleViewPanel`, the Drum Machine's rows, Drum Pads' tiles, the Clip Launcher |
| The ring round Record | `TransportBar`: `ring` |

Each of these is told of a change after it's made, sees what's new against what
it last drew, and only draws it differently for a moment: nothing waits for it.

How it all looks, the spaces, corners and times, is in one place:
`theme::style` in `Source/App/Theme.h`, beside the colours.

## How to use it

```cpp
kf::ui::Motion open { *this };                 // this view is drawn again as it goes
open.to (1.0f, { 180 });                       // there in 180 ms, settling
g.setColour (a.interpolatedWith (b, open.now()));
kf::ui::Motion page { *this, 1.0f, [this] { placePage(); } };   // told at each step instead
open.jump (0.0f);                              // there at once
```

Told to go somewhere else on the way, it goes from where it is. Told the same
again, it carries on. A `Motion` belongs to its view, so it goes when it does.

## Threads

The message thread's only.

## Each system

Things are where they're going at once when the system asks for less motion:
the Mac's **Reduce Motion** (`ScreensMac.mm`), Windows' **Animation effects**
(`SPI_GETCLIENTAREAANIMATION`). Linux has no one setting for it.

## Switches and settings

`setMotionOn (false)` turns it all off. `setMotionClock` gives a test its own
clock. `KALIBRE_TEST_FILM=<folder>` with the "(0207)" app tests keeps each
frame as a picture, to make a film from.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Nothing moves; everything's there at once | The system asks for less motion, or the view isn't in a window on screen | System Settings > Accessibility > Display > Reduce Motion |
| Only some of a panel moves | The view isn't lively | `setLively (true)` on the panel; what's in it follows |
| A window keeps drawing with nothing changing | A `Motion` told a new place at every frame | `View::wantsFrames()` says which view is asking |

## Parity with JUCE

None needed: JUCE's Kalibre had no movement. What isn't lively is drawn as it
was, held by the same kept pictures.

## Measures

Following what's lit, playing a song of 400 tracks of 2,000 notes: 0.07 ms a
frame, debug build (the test holds it to 8); a held note asks for nothing to be
drawn again but the playhead's strip.

A song of 400 tracks with a clip of 100,000 notes, a note and a track added and
the five frames after, debug build on the musician's Mac: 854 ms with no
movement, 869 with (the app test holds it to 1.6 times). The tests hold it to ending at the same picture, to the
pixel, as with no movement, and to asking for no frames once it's there.

## History

- 22 December, 0207: made, with the browser the first panel to use it; then every
  panel, and what's added, deleted, opened and closed.
- 22 December, 0207: `Comings`, `Playing` and `rowsChanged`, for everything else that
  comes and goes, and what's playing.
