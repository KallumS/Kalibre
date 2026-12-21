# Kalibre's own LADSPA hosting (`kal::ladspa`)

**In one sentence:** finds, opens and plays LADSPA plug-ins (Linux's
simplest kind: an effect with knobs and no window) with Kalibre's own code,
exactly as JUCE's LADSPA hosting did.

**Status:** Kalibre's own on Linux (stage 6, 0199 layer 4), the only one
since layer 7 (`KALIBRE_JUCE_HOSTING` and `KALIBRE_JUCE_SCAN` gone).
**Code:** `Source/Engine/LadspaHost.*`, `Source/Engine/LadspaAbi.h` (the
standard's interface, in Kalibre's own words) · **Tests:**
`Tests/App/TestOwnLadspa.cpp`, with the test library
`Tests/Plugin/TestLadspa.cpp` · **Decision:** 0199

## What it does

A LADSPA plug-in is a library (a `.so` file) holding one or more plug-ins.
Kalibre finds the libraries in the folders LADSPA's convention names, asks
each what plug-ins it holds, and lists each one; opened, a plug-in is one of
Kalibre's own (`kf::plugins::Plugin`), held for JUCE's graph as the CLAP
host's are (`OwnProcessor`), so the rack, automation, songs and the rest
treat it as any plug-in.

Everything follows JUCE's LADSPA hosting step for step, so a song saved
with either opens with the other and sounds the same:

- **Finding them:** the `.so` files in `LADSPA_PATH` (its `:`s read as
  `;`), then `~/.ladspa`, `/usr/local/lib/ladspa` and `/usr/lib/ladspa`,
  each folder searched all the way down.
- **The list:** a library's plug-ins are numbered by their place in it (0,
  1, 2…), that number its identifier, named by each plug-in's name; the
  maker, category ("Effect"), version ("1.1") and channels are the first
  plug-in's, for all of them (JUCE's way).
- **Opening one:** in its library's folder while it opens; the library kept
  open while any of its plug-ins is.
- **Its knobs:** each control port, in port order, its number its ID; the
  standard's hints (bounds, logarithmic, whole numbers, switches, by the
  sample rate, defaults) read as JUCE reads them; an output port (a meter)
  is a knob that can't be automated. Its words: the plug-in's own number
  (four decimals, or a whole number).
- **Its channels:** each audio port; as it's set up to play, its main sets
  are made its own counts again (JUCE's `setPlayConfigDetails` from inside
  the plug-in, `Processor::channelsAsked`).
- **Playing:** in place through `run`, or through `run_adding` into a
  buffer of its own made before it plays (JUCE's made it as it played).
- **State:** each knob's 0..1, as floats.
- **Programs:** none; choosing one puts every knob back to its default.

JUCE's ways kept as they are, for now (each a fix for once JUCE is gone):

- The plug-in is started at 44.1 kHz whatever the song's rate (JUCE's asks
  its own rate before it has one). A plug-in that times things itself (a
  delay, an oscillator) runs a little slow or fast at other rates.
- As it's set up to play, the first knob is moved and back ("to force some
  plugins to initialise the sample rate", JUCE's words): a knob bounded
  only below then reads its 0..1 as the number itself.
- The list's channels for all of a library's plug-ins are its first's.

## How to use it

Through the plug-in manager, as any format: `PluginManager::createInstance`
opens a LADSPA plug-in with `ladspa::create` when `ladspa::chosen()`; the
scan helper describes a library with `ladspa::describe`.

```cpp
for (auto& d : kal::ladspa::describe ("/usr/lib/ladspa/amp.so"))
{
    kf::String error;
    auto p = kal::ladspa::create (d, 48000, 512, error);   // null, and error says why
}
```

## Threads

`describe`, `create` and the knobs' words: the message thread (or the scan
helper's). `processBlock` on the audio thread: no memory asked for, no
lock, no wait.

## Each system

Built on the Mac and Linux (the tests run on both); not on Windows, where
LADSPA isn't used. Kalibre lists LADSPA plug-ins on Linux only, as JUCE's.

## Switches and settings

- None of its own (JUCE's hosting and scan, which `KALIBRE_JUCE_HOSTING` and
  `KALIBRE_JUCE_SCAN` brought back, are gone, 0199 layer 7, piece 5c).
- A plug-in apart (in its own helper) is opened by the hosting Kalibre chose.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| "Unable to load LADSPA plug-in file" | The library wouldn't open, has no `ladspa_descriptor`, or the plug-in wouldn't start | Run `ldd` on the `.so`; report it with the plug-in's name |
| A LADSPA plug-in missing from the list | Not in `LADSPA_PATH` or the usual folders, or not a `.so` | Check the folder; rescan in the Plug-in Manager |
| A delay or tone a little off at 48 kHz | Started at 44.1 kHz, as JUCE's starts it | Kept for now (see above) |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's LADSPA hosting's answers (Linux) are kept in `Tests/App/References/ladspa/`, and the tests hold Kalibre's to them.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Finding the libraries | "own LADSPA (0199, layer 4): the test library is found…" (Linux: against JUCE's) | passes | passes |
| Each plug-in's description, every field | the same test, the list's XML compared (Linux) | passes | passes |
| Knobs: IDs, names, defaults, words, which can be automated | "…its parameters, their words and defaults…" (Linux: against JUCE's; the Mac: JUCE's rules worked out) | passes | passes |
| Channels, its sets and their names, before and after it's set up | the same test | passes | passes |
| State kept by either opens in the other | the same test (Linux) | passes | passes |
| Sound: in place, run_adding, a generator, knobs moved | "…each plug-in plays as through JUCE's hosting…" (Linux: every sample the same; the Mac: worked out) | passes | passes |
| Started at 44.1 kHz | the same test (failed with 48 kHz on purpose) | passes | passes (kept) |

## Measures

None yet: a LADSPA plug-in's block is the plug-in's own work.

## History

- 14 December 2026, stage 6 (0199 layer 4): written, in place of JUCE's,
  at the musician's asking ("include LV2 and LADSPA on Linux from stage 4
  too").
- 21 December 2026 (0201, step 10): written again in Kalibre's own words: a
  library (`Library`), its plug-in (`Ladspa`) and a control port
  (`ControlPort`), the ports joined to the buffer by one helper, LADSPA_PATH
  read at each ':' or ';'. The same choices, in the same order; its tests
  pass unchanged.
