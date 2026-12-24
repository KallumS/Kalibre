# 0151. Build numbers

> Replaced on 24 December by [0234](0234-version-1.md): Kalibre is 1.0.0, its build's number told beside it.

## Context

30 November: the musician asked for Kalibre to be numbered by its build
("build 423") instead of the point numbers of 0136 and 0145 (1.0.0 to
1.9.0), which had to be chosen and raised by hand with each change.

## Decision

- **Kalibre is "Build N"**, N being the number GitHub Actions gives the run
  of the Build workflow that made it: the number its Actions list shows
  (Build #372). About Kalibre says "Build 372"; the activity log, crash
  reports, MCP and CLAP the same.
- **Nothing is raised by hand.** CI sets `KALIBRE_BUILD` from
  `github.run_number` before configuring; `CMakeLists.txt` reads it (the
  app's bundle version is N.0.0, as JUCE and macOS want three numbers).
  A build made on a computer of its own is Build 0, "made on this
  computer".
- **A release** is a tag `build-N` on `main`, N the number of the build
  being released (the run on `main` after the pull request was merged).
  The release's run takes N from its tag, not its own run number, so the
  release says the same build as the one tried; it's named "Kalibre Build
  N". Tags starting "v" (before this) still release.
- Every push makes two runs (the push and its pull request), so numbers
  jump by two now and then: each is still a build.
- **`docs/CHANGES.md`** is by date: a line for every change, as before, under
  the day's heading; a release's notes name its build. The 1.x versions
  before keep their names there.
- This replaces 0145's rule for raising the version, and 0136's version 1:
  the musician's main DAW since 25 November, now by build.

## Consequences

The number says which run to look at in Actions, and which download it
was. It doesn't say how big a change was; CHANGES.md does. Tested: the
About text starts with "Build" and the number, and no longer says
"Version".
