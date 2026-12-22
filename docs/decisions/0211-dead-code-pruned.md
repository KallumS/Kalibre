# 0211. Dead code pruned, and what was left

## Context

The musician asked (22 December 2026), once the devices' repositories were
pushed: "review the code for Kalibre and the devices to prune dead code. Be very
careful not to break anything, test any code before removing it and after. If
you're not sure about something, just leave it as is".

## Decision

- **Dead means nothing reaches it, by two ways that don't lean on each
  other.** The linker, told to take in every file of Kalibre's and then drop
  what's never reached, for the app, its tests, the picture maker and the
  benchmark together; and the compiler's own warnings for unused functions,
  members and variables, over all 446 files. Then a search of every file for the name,
  as the Mac's linker can't see what only Windows or Linux uses.
- **Taken out of Kalibre**: some forty functions, members and constants
  nobody asked for. Most were left behind by JUCE's going (where a JUCE menu was
  asked for, the old look's palette watcher, a layout handed over by JUCE's
  bus code), by a test that went, or by a
  feature made another way. Nothing seen or heard changes.
- **Taken out of the devices**: variables written and never read, and
  functions never called, in 18 repositories. Shown to the musician, then pushed ("Push them").
- **Left**, being used, or not surely dead:
  - the framework's own public functions (`kf`): it's meant for other
    programs too (its manual names many), so what Kalibre happens not to call isn't dead;
  - what only tests use;
  - the tests' own unused helpers: tests aren't touched to tidy them;
  - `ThirdParty/InstantVirtualInstrument` and `ThirdParty/ScaleView`: not built, kept to
    see what a new version changed (`tools/update_engines.py`);
  - `Engine::dropouts`, `PluginApart::crashReport` and the loudness meter's highest
    momentary reading: measured already, and shown nowhere. They may be wanted;
  - `ParallelGraph::describePlan`, which the framework's manual tells its reader to use;
  - in the devices: the tables that say where memory is, the palettes, and the music theory
    that several devices share (Midi Catalogue uses all of it, so the copies stay the same).

## Consequences

- Less to read, and nothing to port again. A name wanted back is in git
  before this record's commit.
- A new version of the devices isn't needed: they do what they did, so ReaPack
  offers nothing new.
