# 0194. The foundation types (stage 3): text, files, threads and messages, measured first

## Context

Stage 3 of Kalibre's own framework (`docs/research/OWN-FRAMEWORK.md`): the
types everything else is written in. Core keeps its text in `std::string`
(UTF-8) and its JSON in nlohmann/json; the engine and the app keep theirs
in JUCE's `String`, `File`, `Thread`, `Timer`, `MessageManager`, `var`,
`XmlElement` and `ValueTree`. Where they meet, text is converted: 266
`toStdString` calls in the app and the engine, 91 more in the tests. The
uses, counted on 12 December: about 2,350 of `String` and 650 of `File`
in the app and the engine; their most used calls are `isEmpty`,
`getChildFile`, `getFullPathName`, `contains`, `isNotEmpty`,
`getFileNameWithoutExtension`, `existsAsFile`, `length`, `getFileName`
and `trim`.

Stage 2 was finished first: every build green on all three systems
(b2ce0c5, 12 December). The musician's aims (0191) still lead: nothing
lost or worse than with JUCE, a window that never waits, rock-solid
stability. The plan's measures for this stage: build time, and the app
tests.

## Decision

Six layers, in order, each built, tested and documented before the next,
as in stages 1 and 2:

1. **Measured first.** A clean build's time on this Mac, from sources
   already downloaded, and each file's own compile time (Ninja's log),
   so the files that cost most are known; the app tests' count and time;
   and `tools/juce_uses.py`, which counts JUCE's foundation types folder
   by folder, so the stage's progress is a number that goes down.
2. **`kf::String`** (`Source/Framework/Text.*`, no JUCE): UTF-8 in a
   `std::string`, which it hands to Core as it is (a `const std::string&`,
   nothing copied), with the calls Kalibre uses from JUCE's `String` under
   the same names, so moving a file over is mostly changing a type.
   Counting, cutting and comparing go by characters, as JUCE's do, not by
   bytes. Proved against JUCE's: every call on the same text, thousands of
   strings made by chance with accents, emoji and broken bytes, the same
   answers (an app test, where both can be called), plus core tests of its
   own.
3. **`kf::File`** (`Source/Framework/Files.*`): a path, on
   `std::filesystem`, with JUCE's calls Kalibre uses; writing a file whole
   goes through a temporary file swapped in, as JUCE's `replaceWithText`
   does, so a crash never leaves half a song; Move to Trash and Reveal in
   the Finder (File Explorer, the file manager) each system's own way.
   Proved against JUCE's on the same folders, in a scratch folder only
   (0191: never the musician's own files).
4. **Threads, timers and messages**: `kf::Thread` (named, with priorities;
   the audio thread's own priority stays as stage 2 left it), `kf::Timer`
   and `kf::messages::post`. Until Kalibre has its own window (a later
   stage), the message loop is JUCE's: `kf` asks the app for it through
   one small interface the app fills in, so `Source/Framework` still has no
   JUCE. Proved by order and timing tests against JUCE's.
5. **JSON and XML**: the app's JSON through Core's (nlohmann/json); the
   engine's own XML and `ValueTree` state through a small `kf::xml`
   reader and writer that reads and writes exactly what JUCE's did, so
   every song and setting saved before still opens (tests read what JUCE's
   wrote and write what JUCE's would, byte for byte). A plug-in's
   state stays the bytes it gives.
6. **Folder by folder**: the engine first, then the app's own work
   (songs, settings, the browser, the library), then the views, file by
   file, each folder a commit with the app tests passing on all three
   systems. Text a view hands to JUCE's drawing is converted there until
   Kalibre draws its own window; that boundary, and only that one, stays.

Measures: no app test lost or changed to pass; the clean build no slower
(the aim is faster: fewer JUCE headers in each file); `tools/juce_uses.py`
falling folder by folder; KalibreBench unchanged or better.

## Consequences

- Nothing the musician sees or hears changes in this stage. The risk is
  in mistakes made while moving thousands of lines; so each type is proved
  against JUCE's before any file uses it, and the app tests run on all
  three systems after every folder.
- Unlike stages 1 and 2 there's no switch: a moved file uses Kalibre's
  types for good. The switch is the proof before it, and git.
- Files Kalibre saves keep their exact format; nothing new to migrate.

## Layer 1 as built (12 December)

- A clean Debug build on this Mac (8 cores) takes 231 s: 2,302 s of CPU
  over 778 steps. Half of it (1,177 s) is JUCE's modules, compiled again
  for every program that uses them: the app, its tests, KalibreRender and
  KalibreBench each about 170 s, the test plug-ins about 130 s each. Then
  the tests 331 s, the app 318 s, the engine 188 s, Core 152 s, the
  framework 7 s. The slowest of Kalibre's own files take 9 to 11 s each
  (`ProjectFile.cpp`, `Controller.cpp`, `Arrange.cpp`, `AgentTools.cpp`,
  `Engine.cpp`). So the build's biggest saving in this stage is JUCE's
  modules compiled once and shared, not the types; it's a candidate for
  layer 6.
- `tools/juce_uses.py`: 4,950 uses of JUCE's foundation types to begin
  with (2,994 `String`, 889 `File`, 367 `toStdString`, 283
  `MessageManager`, 210 `StringArray`); the app 2,337, the engine 1,349,
  the app tests 1,093.
- The app tests: 427 on the Mac, 416 on Windows, 417 on Linux (b2ce0c5).

## Layer 2 as built (12 December)

- `kf::String` (`Source/Framework/Text.*`, `docs/framework/text.md`):
  UTF-8 in a `std::string`, a `const std::string&` to Core without a copy,
  with about 80 of JUCE's calls under their names.
- Proved against JUCE's `String`: 20,000 strings made by chance, about 80
  calls each, and 20,000 numbers written and read back: no differences.
  On the way: JUCE reads whole numbers with the C library's `atoi` (so a
  "+" counts), compares broken bytes as the characters it reads them as,
  and never joins half a character to the other half; Kalibre's does the
  same.
- One difference on purpose: JUCE stops writing a number with places at
  48 characters; Kalibre's writes it whole.

## Layer 3 as built (12 December)

- `kf::File` (`Source/Framework/Files.*`, `docs/framework/files.md`): a
  path kept as JUCE keeps one, with the about 60 calls Kalibre used from
  JUCE's `File`, on `std::filesystem` and each system's own calls where
  JUCE used them (the Trash, Show in the Finder, hidden files, times, the
  system's places). Writing a file whole goes through a hidden file
  swapped in; unlike JUCE's, a write that fails partway keeps the old
  file.
- Proved against JUCE's `File` on this Mac, in a scratch folder: 20,000
  paths made by chance, 3,432 searches of a folder tree made by chance,
  3,000 texts written and read back byte for byte, 1,500 changes made to
  twin folders, the system's places: no differences. On the way: JUCE's
  single-wildcard listing uses the C library's `fnmatch` (byte by byte,
  A-Z only for case), empty text written makes the file but not its
  folder, and a copy onto something already there fails; Kalibre's does
  the same. JUCE's own copy of a folder into itself never ends on the
  Mac; the test doesn't ask for one.
- Windows and Linux are proved by the same tests on CI.

## Layer 4 as built (12 December)

- `kf::Thread`, `kf::WaitableEvent` (`Source/Framework/Threads.*`) and
  `kf::messages::post`, `kf::Timer`, `kf::AsyncUpdater`,
  `kf::ChangeBroadcaster` (`Source/Framework/Messages.*`),
  `docs/framework/threads.md`. JUCE's timer thread kept step for step.
  `AsyncUpdater` and `ChangeBroadcaster` were added to the layer: Kalibre
  uses them often (167 lines in the app and engine), and they're a message
  and a listener list.
- The message loop: `kf::messages::Loop`, filled in by
  `Source/App/MessageLoop.cpp` (`kal::useJuceMessageLoop()`, called in
  the app, the app tests, KalibreRender and KalibreBench). It posts one of
  JUCE's messages for each of kf's, so the two keep one order. Without it,
  kf runs its own loop (the core tests).
- Proved against JUCE's on this Mac: the same priority as the system
  reports it at all five priorities, and the same name and thread id;
  1,600 messages from four threads, kf's and JUCE's interleaved, in order;
  timers from 1 ms to 250 ms side by side for 3 s, within a call or two of
  JUCE's count and 0.1 ms of its spacing; the same catching up after the
  message thread is held, the same order for restarts, stops and
  `callAfterDelay`; async updates and change messages in the same places.
- Better than JUCE's, on purpose: thread names on Linux cut to the 15
  bytes the system takes (JUCE's longer ones weren't shown), and given on
  Windows in every build.
- Not here: real-time priority (the graph's threads keep JUCE's until the
  engine moves, layer 6) and locks (the standard library's as each file
  moves).

## Layer 5 as built (12 December)

- `kf::XmlElement`, `kf::parseXML` and `kf::xml::toBinary`/`fromBinary`
  (`Source/Framework/XmlElement.*`; named so, not `Xml.h`, which is Core's
  MusicXML reader), `kf::ValueTree` and `kf::var` (`Source/Framework/Tree.*`),
  `kf::json` over Core's nlohmann `ordered_json` (`Source/Framework/Json.*`),
  and `kf::text::serialiseDouble`; `docs/framework/xml-json.md`. JUCE's
  writer and reader kept step for step; the framework library now sees
  `ThirdParty` for nlohmann.
- Proved against JUCE's on this Mac, with nothing on disk: 12,000 random
  trees written in random formats and 4,000 device states, byte for byte;
  3,000 JUCE-written files read and 24,000 spoilt ones, the same answer;
  3,000 ValueTrees written, read back and cut short 15,769 ways, every
  value converted the same; 9,000 JSON values in every format and 18,000
  spoilt texts read, with the same error messages.
- Found by the test, now as JUCE: a property set again to a value that
  counts as equal (0.0 for -0.0, or two doubles within epsilon) keeps the
  old one.
- Left as JUCE's own faults, not copied: a ValueTree cut in the middle of a
  character (JUCE reads past the end of its memory); a DTD's own entities
  (no file Kalibre reads has any). A `kf::ValueTree` is a value, with no
  listeners or undo: the three devices only build one to save and read one.

## Layer 6, first move: every device's state (12 December)

- A test first, `Tests/App/TestOwnState.cpp`, run on JUCE's code and passing
  there: each built-in instrument, Hardware Insert, Container, Multiband,
  Stereo Split and X/Y Morph (a synth inside), with settings moved by
  chance, saves exactly what JUCE's own reader reads and writes again, each
  parameter as JUCE writes it; the drums keep their pad's synth in JUCE's
  block text; 18 JSFX devices and every Lua and Gfx tool save JUCE's tree,
  each value its kind; and each loads back.
- Then those devices moved onto `kf::XmlElement`, `kf::xml`, `kf::ValueTree`
  and the new `kf::base64`; the test passes unchanged. JUCE's names and the
  host's block meet kf's in one place, `Source/Engine/OwnTypes.h`.
- Found on JUCE's code, not changed: a parameter's value can come back a
  last bit different once loaded (0.46841082 as 0.46841079; JUCE's ranges
  round it), and Instrument Creator and Audio Gen change their own data
  when loaded. The test compares those to a millionth, as they always were.
- Then the engine's messages, timers and threads: every "on the message
  thread" call is `kf::messages::post`, every timer that isn't part of a
  window is a `kf::Timer`, and the scanner's and network MIDI's threads are
  `kf::Thread`s. The bridge to JUCE's loop (`MessageLoop.*`) moved into the
  engine, and the scanner's and plug-ins' helper programs install it too.
  The Lua and Gfx tools keep their own text and files in kf's types; text
  they hand to JUCE's drawing, menus and message boxes is converted there.
- The engine's calls the app and the tests make (`luaToolError`,
  `luaToolRun`) still take and give JUCE's text, converted inside the
  engine, so no test changes; they change when the app's folder moves.
- Plug-ins' states in a song, ARA's archive and the VST3 host's own state
  through `kf::base64` and `kf::xml` too.
- What stays at JUCE's edge for now: most of the engine's remaining text is
  in classes that are JUCE's (each processor's `getName`, a plug-in
  format's descriptions, the sound-card types, editors). Converting it
  only adds conversions; it goes when those classes stop being JUCE's
  (Kalibre's own hosting and devices by default, then stage 5's window).
  `tools/juce_uses.py` counts the lines that override JUCE's calls as
  "edge", apart from what can move now.
- `Source/Engine`'s JUCE uses: 1,349 to 1,179 (221 of them at the edge).

## Layer 6, the app's own work: song files (12 December)

- The song files' commands (Archive, Collect and Save, Relink, templates,
  Final Cut XML, MusicXML, DAWproject, video, the batch export and the
  articulation maps' import) take and keep `kf::File` and `kf::String`.
  What they hand to JUCE's zip, streams and audio files is converted there,
  until stage 4 and the zip's own replacement.
- `Controller::say`, the message line, takes `kf::String`, so every caller
  can move at its own pace; the line itself is a view and stays JUCE's.
- `kf::String` gained JUCE's `<<` for building a message, proved against
  JUCE's in an app test and on its own in a core test.
- Calls the tests make with JUCE's types stay JUCE's where one of them is
  overloaded (`importDawProjectTracks` takes one file or a list).
- `Source/App`'s JUCE uses: 2,337 to 2,213 (the song files), then 1,825 (the browser's patches, Kontakt, the library's index and the Controller).
- Then the browser's patches (`PatchSources`) and Kontakt loading
  (`KontaktLoad`): the players' lists and the kept patches read and written
  with kf's files and text; a list of lines is a `std::vector<kf::String>`
  joined by `kf::join`. Kontakt's kept states keep their names (kf's
  `hashCode64` and file times are JUCE's, proved in layers 2 and 4), so
  states kept before are found. The drop onto Kontakt's window stays
  JUCE's: it's the window.
- Then the Controller: every call it takes text or a file through now takes
  kf's (`apply`, `say`, `logActivity`, opening, saving, exporting,
  importing, presets, scripts; JUCE's still taken, through the bridge), and
  the info line it writes is kf's, converted by the top bar where it's
  drawn. What it hands to JUCE's audio files and the engine's rendering is
  converted there until stage 4; its folders and the song's file stay
  JUCE's until the views that read them move, so no test changes.
- The agents' tools, REAPER scripts, random songs and note fixing too.
  Left at JUCE's edge, as the engine's were: the MCP server (JUCE's
  sockets and URLs), control surfaces (JUCE's OSC), keys (JUCE's key
  presses) and crash reports (signal-safe buffers filled from JUCE's text);
  each moves with the part of JUCE it's built on.
- The orchestral tools (the export queue, the library database, track
  presets, auto-freeze), audio editing and presets too; what they hand to
  JUCE's WAV writer and the engine's rendering is converted there, until
  stage 4.
- The views, first pass: each view's text and files made kf's, and every
  line that hands them to JUCE's drawing, menus or controls kept JUCE's,
  the one boundary this layer keeps. Where that left a file unbuilt, it
  was put back whole for a second, hand-made pass. Moved this way: the
  arrangement's tools, the CC lanes, the meters, notation, the Note
  Splitter's editor, the piano roll's tools, the settings windows and the
  swipe watcher. Left for the second pass: the arrangement, the browser,
  the device rack, the library, the mixer, the top bar, the menus and the
  rest (24 files), most of whose text goes straight to JUCE's drawing.
- The views, second pass, by hand: the arrangement, the browser, the
  device rack, the library, the mixer, the top bar, the menus, the piano
  roll, the plug-in manager and its pictures, the sample editor, the
  studio, the video view, the keys and the rest. Their text and files are
  kf's; `toJuce` stands only where they're handed to JUCE's drawing,
  menus, buttons, dialogs and file choosers. What a test reads as JUCE's
  stays JUCE's (the plug-in manager's rows), and what the plug-in manager,
  the sampler and the theme's tooltips take is converted at their door.
  `tools/juce_uses.py`: Source/App 1643 uses to 1251.
- A mistake the first passes made and this one mended: the word "File" in
  words on screen ("File > New from Template", the File menu itself) had
  been turned into the type's name, `kf::File`. The menus' test caught the
  File menu; a check of every quoted text in Source found 13 more (the
  agents' tool description, the message line's hints, the backup and
  tempo dialogs) and some comments, all put back.
