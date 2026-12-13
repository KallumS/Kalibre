# The window's own views, menus, controls, text and windows (`kf::ui`)

**In one sentence:** everything in Kalibre's window that isn't the heavy
views (menus, questions, buttons, sliders, text boxes and the windows
themselves) made by Kalibre, so it answers as quickly as the heavy views do
and depends on no one else's framework.

**Status:** JUCE's, being replaced (0197, stage 5b). Layer 1 is done: what's
to replace counted, and JUCE's numbers measured, so Kalibre's own can be held
to them. No `kf::ui` code yet.
**Code:** none yet (layer 2 starts `Source/Framework/Ui.*`); the counting in
`tools/juce_uses.py --ui`, the measures in `tools/Bench.cpp` (`uiTimes`) ·
**Tests:** `Tests/App/TestOwnUi.cpp` · **Decision:** 0197

## What it does

Today JUCE makes Kalibre's window: each view is a JUCE `Component`, its
mouse and keys are JUCE's, its menus are JUCE's `PopupMenu`, its questions
JUCE's `AlertWindow`, its buttons, sliders and text boxes JUCE's, and its
windows JUCE's. Stage 5b replaces them a layer at a time (0197): the views,
then menus and questions, controls, text, and the windows, each behind a
switch until it's at least as good.

Layer 1 counts what's left to replace and measures JUCE's, before anything
changes:

- `python3 tools/juce_uses.py --ui`: JUCE's window side in Kalibre's own
  code, by the layer that replaces it (`--files` for each file).
- `KalibreBench out --ui`: how long a menu, a question, a settings window
  and a typed character take, from asked for to drawn (`ui.*`).
- App test "ui (0197, layer 1)": what a screen reader finds in the window,
  every control and whether it can say a name for it.

## How to use it

Nothing to use yet. To count and measure:

```sh
python3 tools/juce_uses.py --ui            # by layer
python3 tools/juce_uses.py --ui --files    # by file
./build/KalibreBench_artefacts/Release/KalibreBench out --ui
```

## Threads

The message thread, as JUCE's.

## Each system

The counts are the same everywhere. `ui.*` needs a screen (menus and windows
do), so it's left out under CI's Linux without one.

## Switches and settings

None yet. Each layer brings its own, JUCE's way kept behind it.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| The screen-reader test finds no controls | JUCE gives a view's screen-reader side only once it's in a window on screen | The test puts the window on screen; under CI's Linux, `xvfb-run` gives it one |
| `ui.*` missing from a benchmark | No screen | Run it where there is one |

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| A screen reader finds every control and can say its name | app test "ui (0197, layer 1)" | 72 controls in the demo song's window, 70 named (the arrangement's two scroll bars aren't) | not yet |
| A menu opens quickly | `ui.menu` | 10.6 ms | not yet |
| A question opens quickly | `ui.question` | 13.6 ms | not yet |
| A settings window opens quickly | `ui.settingsWindow` | 17.3 ms | not yet |
| Typing shows at once | `ui.type` | 0.08 ms a character | not yet |

## Measures

`ui.*` on the musician's Mac (Release, 13 December, before layer 2): a
menu 10.6 ms, a question 13.6 ms, a settings window 17.3 ms, a character
typed 0.08 ms. JUCE's window side in Kalibre's own code: 2,024 uses in 115
files (views 1,348, menus and questions 342, controls 258, text 16,
windows 60).

## History

- 13 December 2026: begun (0197, layer 1): counted and measured.
