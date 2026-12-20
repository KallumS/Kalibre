# Plug-in descriptions, the plug-in list and finding plug-ins (`kf::plugins`)

**In one sentence:** what Kalibre knows of each plug-in it has found, the
list of them it keeps between sessions, and how VST3s and Audio Units are
found and described, all as JUCE's were.

**Status:** in use (stage 6, 0199 layer 4). The plug-in manager keeps its
list in Kalibre's own, with Kalibre's own text, files and XML; the browser,
the Plug-in Manager, the menus and the rest read descriptions as Kalibre's.
VST3s and Audio Units are found and described by Kalibre's own scans
(`kal::vst3`, `kal::au`), by default, everywhere; CLAP was already
Kalibre's own; LADSPA (Linux) is Kalibre's own, found and hosted
([ladspa-host.md](ladspa-host.md)); LV2 (Linux) is found, opened, played and shown by Kalibre's own ([lv2-host.md](lv2-host.md)).
Kalibre's own hosting, the only one since 0199 layer 7, makes each VST3 and Audio Unit a **`Plugin`**, one of Kalibre's own
processors; CLAP, Kalibre's own hosting from the start, is one too.
**Code:** `Source/Framework/PluginDescription.*`, `Source/Framework/PluginList.*`, `Source/Framework/Plugin.*`;
`Source/Engine/OwnPlugins.h` (each to JUCE's and back); the scans in
`Source/Engine/Vst3Host.cpp` and `AuHost.mm` (their end), used by `PluginManager.cpp` · **Tests:** `Tests/App/TestJuceGone.cpp` · **Decision:** 0199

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

- **Finding VST3s** (`kal::vst3::findFiles`, `describe`): the `.vst3`
  files in `VST3_PATH` and each system's usual folders (searched all the
  way down); each one's plug-ins from its `moduleinfo.json` when it has
  one (nothing loaded), else by loading it and asking its factory, as
  JUCE's: its names, maker, version, kind ("Fx|Delay"), whether it's an
  instrument or has ARA, its channels (when loaded) and both identifiers,
  hashed as JUCE's hashes them. A plug-in needs another look when its
  file's time changes.
- **Finding Audio Units** (`kal::au::findIdentifiers`, `describe`): every
  one the Mac knows, by identifier ("AudioUnit:Synths/aumu,Abcd,Mkr "),
  AUv3s left out of a scan as JUCE's; each described by opening it, ARA
  included. One needs another look when its version changes.

- **`Plugin`** (`Plugin.h`): a hosted plug-in as one of Kalibre's own
  processors (`kf::audio::Processor`, see [processor.md](processor.md)),
  with what JUCE's `AudioPluginInstance` adds: `describePlugin()`, its
  parameters given as a tree of `ParameterGroup`s (`setParameterTree`:
  each added in the tree's order, depth first, as JUCE's
  `setHostedParameterTree` numbers them; given again, the old ones go and
  whoever holds it is told), its own bypass parameter and a bypassed block
  of its own, offline rendering (`setNonRealtime`), its rate and block
  size, and whether it has a window. Its window is a `PluginView`
  (`openView()`): the plug-in draws in a view the system embeds
  (`kf::ui::NativeChild`, see [ui.md](ui.md)), sized in the window's
  points, the plug-in's own resizes told (`onResized`), Kalibre's passed on
  within what it allows (`allowed`, `resize`). Until the graph is Kalibre's
  own a device panel carries it (`kal::PluginViewEditor`, a
  `kal::DevicePanel` since 17 December); a window of
  Kalibre's own (`kal::PluginWindow`) holds the view straight, nothing of
  JUCE's between. `PluginParameter` answers in JUCE's hosted parameter's
  words. `kal::vst3::create` and `kal::au::create`
  give one held by `kal::OwnProcessor` (`kfOf<kf::plugins::Plugin>`).
  ARA: its factory (`araFactory()`) and joined to a document
  (`joinAraDocument`), as opaque pointers, so kf needs nothing of ARA's;
  see [vst3-host.md](vst3-host.md). Kalibre's ARA host
  (`Source/Engine/AraHost.cpp`) asks the device's own plug-in for both
  since 17 December (`startAra (DeviceInstance&)`), never JUCE's face.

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
Finding and describing plug-ins happens in the scan's helper, on its
message thread (an AUv3 isn't opened there, as JUCE's won't). Nothing here
is for the audio thread.

## Each system

The description and list are the same everywhere. VST3's usual folders:
the Mac's `~/Library/Audio/Plug-Ins/VST3` and `/Library/Audio/Plug-Ins/VST3`;
Windows' `…\AppData\Local\Programs\Common\VST3` and
`C:\Program Files\Common Files\VST3`; Linux's `~/.vst3`,
`/usr/local/lib/vst3`, `/usr/lib/vst3` (`lib64` where those exist). Audio
Units are the Mac's alone.

## Switches and settings

None. `KALIBRE_JUCE_SCAN` and `KALIBRE_JUCE_HOSTING`, which brought JUCE's
scans and hosting back, are gone (0199 layer 7, piece 5c): the plug-in
manager keeps a list of Kalibre's own formats (`Source/Engine/PluginFormats.*`:
Audio Units on the Mac, VST3, LADSPA and LV2 on Linux, CLAP, in JUCE's
order), each finding, describing and opening its own, where it kept JUCE's
format manager. Tests add a made-up format (`PluginManager::extraFormats`),
and keep JUCE's hosting to compare with themselves (`testing::setJuceHosting`
and `testing::juceIfAsked` in `Tests/App/JucePlayed.h`, used for a kind a
test asks JUCE's of with `vst3::choose (false)` and the like): Kalibre knows
only whether it's there (`PluginManager::juceToCompareForTests`, never set in
Kalibre) and has no JUCE plug-in types since 0199 layer 7, piece 5c, step 7.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A song's plug-in "not found" though it's installed | Its identifier string no longer matches (the hash or hex written differently) | The description's parity test; compare the song's id with `createIdentifierString()` |
| The Plug-in Manager's order changes after a restart | The list read back in a different order from JUCE's | The list's parity test (it saves and reads back by chance) |
| Plug-ins forgotten after a restart | The list's XML not read | Read `Kalibre/Plug-ins.xml` (or the list file named in the Plug-in Manager) |
| A VST3 missing from a scan | Not in the folders searched, or its `moduleinfo.json` unreadable and it won't load | The helper's messages (Plug-in Scan.log) say what it found; the VST3 scan's test compares it with JUCE's |
| Every plug-in scanned again each time | Its "needs another look" answer differs (a file time, an AU's version) | Compare the list's `lastFileModTime` or `version` with the file's |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Identifier strings, duplicates, matches, the saved XML and reading it, on 2,000 descriptions made by chance (accents, symbols, negative ids, large times) | "stage 6 (0199, layer 4): Kalibre's own plug-in description…" | passes | passes |
| The list's order, finding, turning off, saving and reading back, on 3,000 changes by chance; watchers told once, later | "stage 6 (0199, layer 4): Kalibre's own plug-in list…" | passes | passes |
| A song's form of a description (one line, no header) | "stage 6 (0199, layer 4): Kalibre's own plug-in description…" | passes | passes |
| A list file JUCE's wrote, read by the plug-in manager and saved as JUCE's would have | "stage 6 (0199, layer 4): the plug-in manager keeps its list in Kalibre's own…" | passes | passes |
| VST3: the test plug-ins (ARA's too) described from their `moduleinfo.json` and, a copy without it, by loading them; the files in the usual folders (333 on the musician's Mac); every one of them with a `moduleinfo.json` described from it (97) | "stage 6 (0199, layer 4): Kalibre's own VST3 scan…" | passes | passes |
| Audio Units: every one listed, with AUv3s and without (44 on the Mac); each one's name, presence and age; the test plug-in and Apple's own described by opening them (41) | "stage 6 (0199, layer 4): Kalibre's own Audio Unit scan…" | passes | passes |
| The plug-in manager: what a scan would look at (398 on the Mac), and the test plug-in and Apple's AUDelay scanned in its helper, the same both ways | "stage 6 (0199, layer 4): the plug-in manager scans with Kalibre's own…" | passes | passes |
| Windows' and Linux's VST3 folders and real plug-ins | CI (the test plug-in and the folders); real plug-ins by hand | passes | to check |
| A VST3 or Audio Unit hosted as Kalibre's own processor: described as the list knows it, the same parameters JUCE's kind shows | "stage 6 (0199, layer 4): Kalibre's own VST3 and AU hosting makes Kalibre's own plug-ins…" | (JUCE's kind) | passes |
| …and everything the own hosting tests check (parameters, words, programs, buses, MIDI, latency, sound, state, windows, the right-click menu, apart in a helper), with it held | "own hosting" (11 tests), both ways | passes | passes |
| Real plug-ins hosted so | by hand, in the UAT | passes | to check |
| A plug-in's own window as a view the system embeds, held straight in Kalibre's window (no JUCE part between), drawn as JUCE's hosting draws it, its size and resizing (VST3, AU) | "own hosting (0199, layer 4): a plug-in's own window is a view the system embeds…", both ways | (JUCE's part between) | 0 pixels apart, whole and made bigger |
| …and the same window anywhere else (JUCE's windows, a helper's), and every "own hosting" test | "own hosting" (12 tests), both ways | passes | passes |
| A CLAP's window held straight; its own resize followed; Kalibre's passed on; no smaller than it allows (Mac: the test CLAP has a window there only) | "clap hosting (0199, layer 4): the test CLAP's window…", both ways | (none) | passes |
| Windows' and Linux's plug-in windows (a child HWND, an X11 window) | CI (the test VST3); real plug-ins by hand | passes | to check |
| CLAP (no JUCE hosting to compare with: proved against itself as it was, with the test CLAP, `Tests/Plugin/TestClap.cpp`): described, its knobs and words, the hidden one left out, its buses and sidechain, latency, state, sound, notes through, a knob it turns itself with its gesture | "clap hosting: " (3 tests), both ways | (none) | passes |

## Measures

None yet.

## History

- 16 December 2026: the plug-in manager on Kalibre's own formats
  (`PluginFormats`), JUCE's format manager, `ClapPluginFormat`,
  `KALIBRE_JUCE_SCAN` and `KALIBRE_JUCE_HOSTING` gone (0199 layer 7, piece
  5c). CLAP's folder walk compared with JUCE's (a hidden file left out
  caught); the scan's comparison now asks JUCE's formats itself.
- 14 December 2026: **a plug-in's own window as a view the system embeds**
  (`PluginView`, `Plugin::openView`). VST3s, AUs and CLAPs draw in a
  `kf::ui::NativeChild` (an NSView, a child HWND, an X11 window) in place of
  JUCE's NSViewComponent, HWNDComponent and XEmbedComponent; a window of
  Kalibre's own holds it straight. The test failed first (a JUCE part
  between, in each window). A VST3 attached to its view before the view was
  in a window was now and then drawn half a point wider in its helper (the
  helper's picture test, 3 runs in 12); attached once it's in one, as JUCE's
  was, 8 runs in 8 match. The test CLAP has a window on the Mac
  (`TestClapGuiMac.mm`); a CLAP window made smaller than it allows now
  stays as small as it can be, as a VST3's does; a CLAP whose window can't
  be made shows its knobs (JUCE's generic panel), not a line of words.
- 14 December 2026: **CLAP** is a `Plugin` too, held by `OwnProcessor`. First a
  test CLAP written in CLAP's own C API (JUCE builds none) and two tests of
  CLAP hosting as it was, which found a bug: a knob the plug-in turned
  within one block lost its gesture's start (fixed, test first). Then the
  third test, failing first (JUCE's kind), passes with it converted; the
  sidechain turned on at first, on purpose, is seen.
- 14 December 2026: **a plug-in as Kalibre's own processor**
  (`kf::plugins::Plugin`, `Plugin.h`): Kalibre's own VST3 and Audio Unit
  hosting (`KALIBRE_OWN_HOSTING`) now make one, held for JUCE's graph by
  `kal::OwnProcessor` as the built-in devices are. What a hosted plug-in
  has beyond any processor: its description, its parameters in its own
  groups (numbered as JUCE's numbers them), its own bypass (among its
  parameters, a VST3's, or apart, an AU's), offline rendering, its rate
  and block size, whether it has a window; a `PluginParameter` with JUCE's
  hosted parameter's words ("On"/"Off", the number). Its window is still a
  JUCE editor, made for its holder. Proved by "stage 6 (0199, layer 4):
  Kalibre's own VST3 and AU hosting makes Kalibre's own plug-ins…" (failed
  first: the VST3 one, then the AU one, were JUCE's kind) and by every
  "own hosting" test, both ways, unchanged.
- 14 December 2026: the description and the list made; each test broken on
  purpose once (negative ids written as 64-bit hex; plug-ins added last) to
  see it fail (4,113 and 3,638 differences).
- 14 December 2026: the plug-in manager on them (its whole file on
  Kalibre's own text, files and XML); the browser, the Plug-in Manager,
  the menus, the pictures and the tests' plug-ins too. The manager's test
  failed first (its list was JUCE's).
- 14 December 2026: Kalibre's own VST3 and Audio Unit scans, used by the
  plug-in manager by default (`KALIBRE_JUCE_SCAN=on` for JUCE's). Each test
  broken on purpose to see it fail (a version, an identifier, an
  instrument flag, a kind of Audio Unit left out, the helper's version);
  one break first went unseen (inputs for outputs: the test plug-ins have
  two of each), so the tests break what they can show.
