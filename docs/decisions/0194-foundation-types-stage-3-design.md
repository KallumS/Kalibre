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
