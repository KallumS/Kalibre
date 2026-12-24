# What would go into each device's own repository

**Since:** the musician chose "Themes and line removal", with the fades too. Done as
[0210](../decisions/0210-the-scripts-own-themes-and-fades.md); what's below is the list
they chose from. Pushed on 22 December.

22 December 2026. The musician asked for the latest device changes ("the new
framework, animations and the theme changer") to go to the devices' own
repositories, and to be shown what goes into each before any push. **Nothing
has been pushed to them.** This is that list.

## What is and isn't in the scripts

| Change in Kalibre | Where it lives | In a repository today? |
| --- | --- | --- |
| No line under a chosen button (0205) | A few lines of each script ("edits" in `Engines/engines.json`) | Can go now |
| The theme's colours (0205) | Kalibre, round the script: it turns the colours the script draws | No: a script in REAPER would need a theme choice of its own |
| Fades (0207) | Kalibre, round the script | No: a script would need its own |
| The framework (`kf`) | Kalibre | Only means something for the two C++ plug-ins, below |

## Repository by repository

**The line's removal** (15), each with the tests and pages that ask for the line:

- JSFX: Midi Evolver, AutoCC, Reese Basser, Instrument Creator (three places),
  MIDI Production Center (its chosen tab is red instead), Audio Drawer, Filter
  Drawer, EQ Drawer, Waveshape Drawer, Audio Gen.
- Lua: Good Idea, Midi Catalogue, Starting Blocks, Starting Blocks Notation,
  Orchestration Helper.

The line was put there on purpose, so that what's chosen isn't told by colour
alone (Apple's guidance; a decision record in most of them). Their own tests
check for it, so they'd change with it, and so would READMEs, CLAUDE.md and those records.
Each is published through ReaPack (`index.xml`), so a new version there is what
reaches REAPER users; every one is public.

**Something else, or nothing:**

- Transient Shuffler: a real fix is waiting, KallumS/Transient-Shuffler#4 (its
  window's drawing could change how many voices it played). Kalibre has it.
- Midular: could be made sharp on a Retina screen in REAPER (it never asks for
  the finer pixels). MIDI Production Center doesn't ask either.
- Reverberator, Legato Creator: nothing.
- DAW Battle Pass: nothing (Kalibre colours it from outside); its own chosen
  buttons have the line in REAPER.
- Instant Virtual Instrument (JUCE, about 6,800 lines with tests) and ScaleView
  (JUCE, about 2,400): Kalibre has its own copies on `kf`. Their repositories
  build a VST3 and an Audio Unit; `kf` *hosts* plug-ins but has no part that
  *makes* one (only the test plug-ins, `Tests/Plugin/Own`, do that). That part
  would have to be written first: a project of its own.

**Branches:** Starting Blocks' and Starting Blocks Notation's `plugin` branches (which
Kalibre carries) and `main` have moved apart (7 commits one way, 3 the other), so a change
goes to both. Audio Drawer and Legato Creator have only a working branch, no `main`.

## A theme choice in the scripts themselves

Practical for the JSFX: nearly all set every colour through one or two
places (MIDI Production Center six, Instrument Creator five). It would be new
work in each, with Kalibre's 11 themes, tested in each repository, and
Kalibre would tell the script to keep its first colours so they aren't
turned twice.
