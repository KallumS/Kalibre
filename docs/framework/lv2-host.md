# Kalibre's own LV2 hosting (`kal::lv2`)

**In one sentence:** finds, and in time opens and plays, LV2 plug-ins
(Linux's open plug-in standard) with Kalibre's own code, exactly as JUCE's
LV2 hosting did.

**Status:** half-way (stage 6, 0199 layer 4). Finding them and how the list
knows them: Kalibre's own, by default on Linux (`KALIBRE_JUCE_SCAN=on` for
JUCE's). Opening and playing them, and their windows: still JUCE's, next.
**Code:** `Source/Engine/Lv2Host.*` · **Tests:** `Tests/App/TestOwnLv2.cpp`,
with Kalibre Test Plugin built as an LV2 · **Decision:** 0199

## What it does

An LV2 plug-in comes as a bundle, a folder ending `.lv2` holding the
plug-in's library and its description in Turtle (`.ttl`) files; each
plug-in is known by a URI of its own. Kalibre reads them with lilv, LV2's
own library for it (ISC licensed; the copy that comes with JUCE, built into
Kalibre with JUCE's LV2 hosting until JUCE goes).

As JUCE's, step for step:

- **Lilv's world:** made once; every bundle in the usual places loaded,
  then the LV2 standard's own descriptions (what each kind of plug-in is
  called, which kinds are kinds of which), written to a folder in the
  system's temporary files and loaded from there.
- **The usual places:** `LV2_PATH` (its `:`s read as `;`), then on Linux
  `~/.lv2`, `/usr/local/lib/lv2`, `/usr/lib/lv2` (the `lib64` folders on a
  64-bit system that has them), on the Mac `~/Library/Audio/Plug-Ins/LV2`,
  `~/.lv2`, `/Library/Audio/Plug-Ins/LV2`, `/usr/local/lib/lv2`,
  `/usr/lib/lv2`; each searched all the way down for the folders holding
  bundles.
- **Found:** each plug-in lilv knows, its bundle's folder (a bundle with
  two plug-ins is found twice; the list describes the bundle once each).
- **Described** (from its URI, or every plug-in in a bundle): its name (the
  longer name the same), maker, the bundle's file time, audio ports in and
  out, version (minor.micro), kind (its class's label, "Plugin" for a plain
  one), an instrument when it or a kind it's a kind of is a generator, its
  URI as its identifier, and the identifier's hash (JUCE's) as its number.
- **Still there:** its URI still known to lilv's world. Always rescanned.

## How to use it

Through the plug-in manager, as any format: `lv2::findFiles`,
`lv2::describe`, `lv2::stillExists`.

## Threads

The message thread (or the scan helper's): lilv's world is one, not
shared between threads.

## Each system

Built on the Mac and Linux; Kalibre lists LV2 plug-ins on Linux only (the
Mac builds JUCE's LV2 hosting too, for the tests, but doesn't list it:
`PluginManager::addFormats`). Not built on Windows.

## Switches and settings

`KALIBRE_JUCE_SCAN=on`: JUCE's scan finds them.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| An LV2 plug-in missing from the list | Its bundle isn't in `LV2_PATH` or the usual folders | Check where it's installed; rescan in the Plug-in Manager |
| "attempt to map invalid URI" on the terminal | A bundle's path read as a URI | Shouldn't happen (only URIs are looked up, as JUCE's); report it |

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Finding them, in JUCE's order | "own LV2 (0199, layer 4): Kalibre Test Plugin is found and described…" (the Mac and Linux, against JUCE's) | passes | passes |
| Described from a bundle and from a URI, every field | the same test, the list's XML compared (failed with the version written "0-0" on purpose) | passes | passes |
| Opening and playing, knobs, state, MIDI | not yet | passes | not yet (JUCE's still opens them) |
| Its window | not yet | passes | not yet |

## Measures

None yet.

## History

- 14 December 2026, stage 6 (0199 layer 4): the scan, in place of JUCE's,
  at the musician's asking ("include LV2 and LADSPA on Linux from stage 4
  too").
