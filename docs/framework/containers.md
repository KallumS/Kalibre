# Lists that own what they hold (`kf::OwnedArray`)

**In one sentence:** keeps the rows of buttons, sliders and panels a view
makes for itself, and deletes them in the right order when they go.

**Status:** Kalibre's own, written for Kalibre (0201, 21 December), behaving as JUCE's `OwnedArray` did (its first copy, 0199 layer 7, piece 6, step 11, was ported from JUCE's).
**Code:** `Source/Framework/OwnedArray.h` · **Tests:** `Tests/App/TestOwnContainers.cpp` · **Decision:** 0199

## What it does

Many of Kalibre's views make a row of their own controls as they go: the
mixer's strips, the arrangement's track headers, the rack's panels, a
Multiband's band columns, Kalibre Drums' pad rows. Each view keeps them in
a list that owns them: when a control is taken out it is deleted, and when
the view goes, the whole list goes with it.

The order matters: a view's children made after another are deleted before
it ("after it: they go first" in the views' code), so a control never
outlives what it points at. JUCE's `OwnedArray` did this; Kalibre's own
does the same, step for step.

## How to use it

```cpp
kf::OwnedArray<theme::HouseButton> buttons;
auto* b = buttons.add (new theme::HouseButton ("A"));   // the list owns it now
buttons.insert (0, std::make_unique<theme::HouseButton> ("B"));
for (auto* b : buttons) addAndMakeVisible (*b);
buttons.remove (1);              // taken out, then deleted
buttons.removeObject (b);        // the same, found by pointer
auto* mine = buttons.removeAndReturn (0);   // taken out, not deleted: it's yours
buttons.clear();                 // every one, the last first
```

`operator[]`, `getFirst` and `getLast` give `nullptr` when there's none;
an index out of range for `remove`, `swap` or a negative `set` does
nothing; `insert` past the end adds at the end, and `set` past the end
adds there.

## Threads

None of its own: one thread at a time (the message thread, for views). It
takes no lock, as JUCE's with its `DummyCriticalSection`, the one Kalibre
used.

## Each system

The same on all three.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A crash when a window or a device's panel closes, in a control's destructor | Something deleted out of order, or deleted twice (one owned by the list and by another) | The crash report's stack names `kf::OwnedArray<...>::deleteAllObjects`; check the control isn't also owned elsewhere |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/containers/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Adding, inserting (in range, before the start, past the end), removing by index and by pointer, a range, the last few, set, swap, taking one out kept | "kf::OwnedArray (0199 layer 7, piece 6, step 11)…": the same steps on both, every line of what each holds compared (36 lines, 0 apart; with Kalibre's deleting from the first instead, 10 apart); JUCE's lines kept in `Tests/App/References/containers/` (piece 8), passing with JUCE not asked, failing with `removeLast` broken | passes | passes |
| The order things are deleted in: one removed taken out first, a range from its first to its last, clearing and the list going from the last to the first | the same test, each deletion logged with how many the list still held | passes | passes |

## Measures

None: it's a list of pointers, as JUCE's.

## History

- 19 December 2026 (0199 layer 7, piece 6, step 11): ported from JUCE
  9.0.5's `OwnedArray` for the views; the app's and engine's 26 lists moved
  to it.
- 21 December 2026 (0201): written again for Kalibre, from what Kalibre's
  code asks of it, not from JUCE's; the same test passes unchanged.
