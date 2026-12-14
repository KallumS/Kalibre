# Plug-in descriptions and the plug-in list (`kf::plugins`)

**In one sentence:** what Kalibre knows of each plug-in it has found, and the
list of them it keeps between sessions, written and read as JUCE's were.

**Status:** in use (stage 6, 0199 layer 4). The plug-in manager keeps its
list in Kalibre's own, with Kalibre's own text, files and XML; the browser,
the Plug-in Manager, the menus and the rest read descriptions as Kalibre's.
JUCE's scanning (its format manager) and hosting are still in use: a
description is turned into JUCE's only where a plug-in is looked for or made.
**Code:** `Source/Framework/PluginDescription.*`, `Source/Framework/PluginList.*`;
`Source/Engine/OwnPlugins.h` (each to JUCE's and back) · **Tests:** `Tests/App/TestJuceGone.cpp` · **Decision:** 0199

## What it does

- **`Description`**: one plug-in's name, longer name, maker, format, file
  or identifier, version, category, channels, whether it's an instrument,
  a shell (Waves) or has ARA, its identifiers and file times. Its
  identifier string ("VST3-Serum-1a2b3c-4d5e6f") is how songs and the
  list name a plug-in; its XML (`<PLUGIN …/>`) is how the list keeps it.
- **`List`**: the plug-ins found, newest first, and the files turned off
  (crashed, or by hand), saved as `<KNOWNPLUGINS>` in Kalibre's plug-in
  list file. Watchers (the browser, the Plug-in Manager) are told of
  changes later, on the message thread, once for several.

Both replace JUCE's (`PluginDescription`, `KnownPluginList`) and keep their
quirks: a plug-in added again (the same file and identifiers) is replaced
where it is, unannounced; a list read back from its XML is in the order
JUCE's reads it (each added to the front).

## How to use it

```cpp
kf::plugins::List list;
list.addType (description);                  // true if new
auto d = list.getTypeForIdentifierString (id);   // null if not there
list.addToBlacklist (file);                  // turned off
auto xml = list.createXml();                 // to save
list.recreateFromXml (*kf::parseXML (text)); // to read back
```

`kal::own (juce::PluginDescription)` and `kal::toJuce (kf::plugins::Description)`
(`OwnPlugins.h`) turn one into the other while both are in use.

## Threads

The list's plug-ins may be read and changed from any thread (a lock of its
own); the turned-off files and the watchers are the message thread's.
Nothing here is for the audio thread.

## Each system

The same everywhere.

## Switches and settings

None: the list file is the same either way.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A song's plug-in "not found" though it's installed | Its identifier string no longer matches (the hash or hex written differently) | The description's parity test; compare the song's id with `createIdentifierString()` |
| The Plug-in Manager's order changes after a restart | The list read back in a different order from JUCE's | The list's parity test (it saves and reads back by chance) |
| Plug-ins forgotten after a restart | The list's XML not read | Read `Kalibre/Plug-ins.xml` (or the list file named in the Plug-in Manager) |

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Identifier strings, duplicates, matches, the saved XML and reading it, on 2,000 descriptions made by chance (accents, symbols, negative ids, large times) | "stage 6 (0199, layer 4): Kalibre's own plug-in description…" | passes | passes |
| The list's order, finding, turning off, saving and reading back, on 3,000 changes by chance; watchers told once, later | "stage 6 (0199, layer 4): Kalibre's own plug-in list…" | passes | passes |
| A song's form of a description (one line, no header) | "stage 6 (0199, layer 4): Kalibre's own plug-in description…" | passes | passes |
| A list file JUCE's wrote, read by the plug-in manager and saved as JUCE's would have | "stage 6 (0199, layer 4): the plug-in manager keeps its list in Kalibre's own…" | passes | passes |

## Measures

None yet.

## History

- 14 December 2026: the description and the list made; each test broken on
  purpose once (negative ids written as 64-bit hex; plug-ins added last) to
  see it fail (4,113 and 3,638 differences).
- 14 December 2026: the plug-in manager on them (its whole file on
  Kalibre's own text, files and XML); the browser, the Plug-in Manager,
  the menus, the pictures and the tests' plug-ins too. The manager's test
  failed first (its list was JUCE's).
