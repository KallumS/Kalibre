# Size limits and the resize corner (`kf::ui::BoundsConstrainer`, `kf::ui::ResizableCorner`)

**In one sentence:** how small, how big and what shape a device's window may be made, and the striped corner at its bottom right to drag it by.

**Status:** Kalibre's own, written for Kalibre (0201, 21 December), behaving as JUCE's `ComponentBoundsConstrainer` and `ResizableCornerComponent` did (its first copy, 0199, was ported from them).
**Code:** `Source/Framework/Resizing.h`, `Resizing.cpp` · **Tests:** `Tests/App/TestResizing.cpp`, `Tests/App/TestDevicePanel.cpp` · **Decision:** 0199 (layer 7, piece 6, step 4)

## What it does

Every device's window in Kalibre has limits: Kalibre Synth's can be made no
smaller than 360 by 160, Scale View's stays twice as wide as it is tall,
a plug-in's follows what the plug-in allows. `BoundsConstrainer` holds
those limits (smallest and largest size, a fixed shape, how much must stay
in view when it's moved off an edge) and turns the size asked for into the
nearest size allowed, from the side being dragged, as JUCE's did.

`ResizableCorner` is the small striped corner some device windows have
(Scale View's, the Lua tools'): dragged, it resizes the view it's in
through its limits. It takes clicks only below its diagonal, as JUCE's.

Both came with the device's window becoming a view of Kalibre's own
(`kal::DevicePanel`, piece 6, step 4), which uses them as JUCE's
`AudioProcessorEditor` did. With them came two calls every view has
(`kf::ui::View`): a child kept on top of its brothers and sisters
(`setAlwaysOnTop`, JUCE's rule: one added later goes behind it), and a view
watched as it moves, resizes and goes (`View::Watcher`, JUCE's
`ComponentListener`).

## How to use it

```cpp
kf::ui::BoundsConstrainer limits;
limits.setSizeLimits (200, 100, 1600, 800);
limits.setFixedAspectRatio (2.0);                       // twice as wide as tall
limits.setBoundsForView (view, { 0, 0, 900, 300 }, false, false, true, true);   // dragged from the bottom right

kf::ui::ResizableCorner corner (&view, &limits);        // resizes `view`
view.add (corner);
corner.setAlwaysOnTop (true);                           // over whatever's added later

struct Follow : kf::ui::View::Watcher
{
    void viewMovedOrResized (kf::ui::View&, bool moved, bool resized) override { /* ... */ }
    void viewBeingDeleted (kf::ui::View&) override { /* still in its parent */ }
} follow;
view.addWatcher (&follow);                              // removed before `follow` goes
```

`checkBounds` changes the rectangle it's given; nothing fails. Limits whose
smallest is over their largest keep JUCE's answer (the largest wins).

## Threads

The message thread only, as every view.

## Each system

The same on all three; only the corner's pointer differs: the Mac's own
diagonal resize cursor (HIServices' `resizenorthwestsoutheast`, the arrow
where it's missing), Windows' `IDC_SIZENWSE`, X11's `bottom_right_corner`.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A device's window can't be made bigger or smaller | Its limits: one size only, or the plug-in's own | Look at what `editors::limitsOf` says for it |
| The corner's drag jumps by a point | Fractions of a point rounded otherwise than JUCE's | `TestResizing`'s corner test drags by fractions |
| A window follows a panel late or not at all | No watcher, or one removed | The plug-in window and the rack watch their panel (`PluginWindow`, `RackPanel`) |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/device-panel/`, `Tests/App/References/resizing/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Sizes kept to the limits, the shape, how much stays in view, any edges dragged | "Kalibre's own size limits keep a view as JUCE's ComponentBoundsConstrainer does…" (9 limits × 9 rectangles × 16 edges) | passes | passes |
| The corner's clicks and drags, by fractions of a point too | "Kalibre's own resize corner is JUCE's ResizableCornerComponent…" | passes | passes |
| A child kept on top | "a view kept on top stays in front…" | passes | passes |
| A view watched as it moves and goes | "a view watched is told it moved or was resized…" | passes | passes |
| A device's window: its limits, corner, the host's scale | "Kalibre's own device panel resizes as JUCE's editor does…" | passes | passes (the scale kept as a number; drawn smaller in step 5, with the rack's clip) |
| The corner's look | by eye | JUCE's grey stripes | the same stripes; the theme's own where it has one |

JUCE's answers to all of these are kept whole (0199 layer 7, piece 8, step c):
`Tests/App/References/resizing/` (the limits, the corners, the order, the
watching, the parents told) and `Tests/App/References/device-panel/` (the
device's window, one active panel), the same on every system; while JUCE is
here it's asked again and must give what's kept. Broken on purpose (a width
let a point past its limit): 188 lines and 6 differ, both tests fail.

## Measures

None: nothing here runs often enough to measure.

## History

- 18 December, piece 6, step 4: ported from JUCE 9.0.5 for the device's
  window of Kalibre's own; `setAlwaysOnTop` and `View::Watcher` added to
  every view, each proved against JUCE's. The corner test caught one
  difference before it was ever used: Kalibre's corner cut a drag's
  fraction of a point off where JUCE's rounds the whole move to the nearest
  point (a drag of 10.6 made the window 10 bigger, JUCE's 11); fixed from
  that failing test. Each parity test was then broken on purpose (a limit
  off by one, a child not kept on top, moved and resized swapped) and seen
  to fail.
- 21 December 2026 (0201): written again for Kalibre, from what it must
  do, not after JUCE's code; the 16 resizing and device panel tests pass
  unchanged.
