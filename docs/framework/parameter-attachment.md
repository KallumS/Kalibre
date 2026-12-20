# Parameter attachment (`kf::audio::ParameterAttachment`)

**In one sentence:** a knob or button on a device's panel moves when the device's control moves, and moving the knob sets the control.

**Status:** Kalibre's own, no JUCE (0199, layer 7, piece 5c, step 4, part 3).
**Code:** `Source/Framework/ParameterAttachment.*` · **Tests:** `Tests/App/TestOwnParameterAttachment.cpp` · **Decision:** 0199

## What it does

Every built-in device's panel (the Container's on, solo, gain and pan, the
Split's, the Hardware Insert's input gain, Kalibre Synth's, Sampler's and
Trombolese's knobs) ties each of its controls on screen to one of the
device's parameters. When the parameter changes (automation, a modulator,
MIDI learn, an undo), the knob follows; when the musician turns the knob,
the parameter is set, as one gesture, so automation in Touch, Latch or
Write hears a hand on it.

It replaced JUCE's `ParameterAttachment`, which tied the panels to JUCE's
stand-ins for the device's parameters (`OwnProcessor`'s `HeldParameter`).
Now the panels hold the device's own parameters; Kalibre's button and
slider links on top of it (`uikf::ButtonAttachment`, `uikf::SliderAttachment`
in `Tests/App/JuceSide/UiJuce.*` (the tests' JUCE half, out of the app since 0199 layer 7, piece 8, step e)) take a `kf::audio::RangedParameter`.

## How to use it

```cpp
kf::audio::ParameterAttachment a (param, [] (float value) { /* show value, in its range */ });
a.sendInitialUpdate();               // the control told the value now
a.setValueAsCompleteGesture (440);   // a click: begin, set, end
a.beginGesture();                    // a drag:
a.setValueAsPartOfGesture (450);     //   each move
a.endGesture();
```

Values given and told are in the parameter's own range (Hz, dB), not 0 to
1. A value the parameter already has isn't set again (no gesture either,
for a click). Nothing to go wrong: a value outside the range is snapped to it.

## Threads

Made, used and deleted on the message thread. The parameter may change on
any thread (the audio thread's automation): then the control is told on the
message thread soon after, once, with the latest value; on the message
thread it's told at once. Deleting it cancels a telling still waiting. The
audio thread only calls the parameter's listeners: this stores a float and
asks for the message thread (`kf::AsyncUpdater`), as JUCE's did.

## Each system

The same on all three.

## Switches and settings

None. JUCE's way is gone from the panels; the comparison test still has
JUCE's `ParameterAttachment` beside it until layer 7, piece 9.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A knob on a built-in device's panel doesn't follow its automation | The panel was tied to another parameter, or the attachment was deleted early | Check the panel ties `*param` (the device's own) and keeps the `uikf::SliderAttachment` as long as the knob |
| Turning a knob doesn't write automation in Touch | The gesture's begin or end didn't reach the parameter | `TestOwnParameterAttachment` compares the gestures with JUCE's |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/parameters/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The control told at once on the message thread, later (once, the latest) from another, never after it's gone | "Kalibre's own parameter attachment tells a control…" | passes | passes |
| Clicks and drags set the same values with the same gestures, the same value never twice | the same test, three ranges (skewed, stepped, symmetric) | passes | passes |
| The panels' knobs and buttons | the Container, Split, Hardware Insert and instruments' tests | passes | passes |

JUCE's log of the steps is kept (0199 layer 7, piece 8),
`Tests/App/References/parameters/attachment.txt`, 153 lines, its values to
six figures; asked live only while JUCE is here.

## Measures

None: it runs only when a control moves.

## History

- 17 December 2026 (layer 7, piece 5c): written from JUCE's, without its undo manager (Kalibre never gave one); the panels' links moved onto it and the devices' own parameters.
