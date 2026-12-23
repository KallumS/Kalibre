# A device's knobs, switches and choices (`kf::audio::Parameter`)

**In one sentence:** what a device shows the host it can change: a knob
with its range, a switch, a choice from a list, a whole number; each
with its value, its words and its steps, Kalibre's own instead of JUCE's
`AudioProcessorParameter` family.

**Status:** Kalibre's own, no JUCE (stage 6, decision 0199, layer 3). Ready
for every device; nothing in the app shows them to JUCE any more (0199 layer
7, piece 5c, step 5, part 4d): a device's generic list of controls is
Kalibre's own (`editors::GenericPanel`). The tests' JUCE view of a device
(`Tests/App/OwnProcessor.h`) still shows them as stand-ins
(`kal::HeldParameter`) until piece 8.
**Code:** `Source/Framework/Parameter.h/.cpp`, `Source/Framework/Processor.h`
(`addParameter`, `getParameters`) ·
**Tests:** `Tests/Framework/TestParameter.cpp` (core),
`Tests/App/TestJuceGone.cpp` ("stage 6 (0199, layer 3): Kalibre's own
parameters give JUCE's values, steps and words…", "…shows JUCE its
parameters…") · **Decision:** 0199

## What it does

The host sees every parameter as a number from 0 to 1. Each kind maps that
to its own value and back, and says it in words:

- `ParameterFloat`, a knob: a `Range` (start, end, an interval it snaps to,
  a skew that gives one end more of the knob's travel, or the three
  mappings given as functions); its words to as many places as the
  interval shows, or given as a function.
- `ParameterBool`, a switch: "On" and "Off", and reads on, yes, true, off,
  no, false or a number.
- `ParameterChoice`: one of a list, its words the choice's own.
- `ParameterInt`: a whole number, halves rounded to even.

Each has a label (its unit), an id and version for saved songs, listeners
told of every change and of gestures (a knob grabbed and let go) by the
parameter's place in its processor, and an owner told last.

All of it the same as JUCE's, sum for sum and word for word, so a device
moved onto it keeps its saved songs, its automation and what it says. Two
of JUCE's quirks kept on purpose: a knob says it's continuous whatever its
interval (JUCE's `AudioParameterFloat::getNumSteps`), and a choice read
from words it doesn't have is the first.

## How to use it

```cpp
struct Split : kf::audio::Processor
{
    Split()
    {
        addParameter (std::make_unique<kf::audio::ParameterFloat> ("gain", 1, "Volume",
            kf::audio::Range<float> (-60.0f, 12.0f, 0.1f, 2.5f), 0.0f, kf::audio::ParameterAttributes { "dB" }));
        addParameter (std::make_unique<kf::audio::ParameterChoice> ("mode", 1, "Split",
            std::vector<kf::String> { "Left, Middle, Right", "Middle and Sides" }, 0));
    }
};
// A host's view, while the graph is JUCE's: OwnProcessor's stand-ins.
if (auto* p = kal::kfParameterOf (juceParameter)) { /* the parameter of Kalibre's own */ }
```

## Threads

`getValue`, `setValue` and `get` are an atomic: the audio thread may read
them. Listeners are told on the thread that made the change, under a
(recursive) lock, as JUCE's are.

## Each system

The same everywhere.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A saved song's knob somewhere else after a device moved | A range or rounding not JUCE's | The parity test compares 3,000 ranges, 1,500 knobs, 500 each of the others |
| Automation not heard on a device of Kalibre's own, or a host not told of a change | The stand-in didn't pass it across | "…shows JUCE its parameters…" checks both ways, once each |
| A change told twice | A stand-in sent back what it was given | The same test counts them |

It writes nothing to the log.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Ranges: intervals, skews (one-sided and symmetric), a skew for the centre, snapping | app parity test | passes | passes |
| Knobs, switches, choices, whole numbers: values, defaults, steps, words at every length, words read back | the same | passes | passes |
| Shown to JUCE: the same values, words, steps and range; changes and gestures both ways, once | "…shows JUCE its parameters…" | passes | passes |
| Groups of parameters (JUCE's `AudioProcessorParameterGroup`) | — | used by the hosts | not yet: a device's groups are its own list (layer 4) |

Since piece 8 of layer 7 (20 December), JUCE's answers for the ranges,
knobs, switches, choices and whole numbers are kept, a file per system
(`Tests/App/References/juce-gone/parameters-mac.txt`). The words read back
are made with Kalibre's own words for numbers (JUCE's `String`'s, held to
it in the text tests) and given to each side as its own text.

## Measures

None yet.

## History

- 14 December 2026: for hosted plug-ins (0199 layer 4): `getName (length)`
  and `getAllValueStrings` may be a parameter's own (a VST3 gives its whole
  title, as JUCE's hosting does), and a plug-in's parameter may be renamed
  (`setNameAndLabel`, its title or unit changed). `kal::ParameterBridge`
  joins one to its JUCE stand-in, shared by `HeldParameter` and the new
  `HeldPluginParameter` (JUCE's hosted kind, as a plug-in's are).
- 14 December 2026: the JSFX devices' sliders are parameters of Kalibre's
  own (a `Parameter` of their own kind, ysfx's curves); shown to JUCE by
  the same stand-ins.
- 14 December 2026: made (stage 6, 0199 layer 3), with
  `Processor::addParameter` and `OwnProcessor`'s stand-ins. Tests first.
- 21 December 2026 (0201): written again for Kalibre, from what each kind
  does, not after JUCE's code; the same values, steps and words (its tests
  and the listeners', controls', LADSPA, JSFX, hosting, modulation and
  state tests pass unchanged).
- 23 December 2026: a value's words are never "-0.00" (the Container's Pan says its own, as JUCE wrote it: its kept answers have it so).
