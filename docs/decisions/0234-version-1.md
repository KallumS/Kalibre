# 0234. Version 1.0.0

## Context

24 December: with JUCE gone, every UAT finding mended and Kalibre compared
with four other programs, the musician called it a true version 1 and asked
for a version in place of the build's number (0151): 1.0.0, then the last
number up with each update unless they say otherwise. They also warned that
Kalibre **has been 1.0.0 before**, and that code and pages mustn't confuse
the two.

## Decision

- **Kalibre is 1.0.0.** It's set in one place, `KALIBRE_VERSION_NUMBER` in
  `CMakeLists.txt`, and reaches the app, its bundle, the Start Screen, agents,
  CLAP and DAWproject files (`KALIBRE_VERSION`).
- **Each update raises the last number**: 1.0.1, 1.0.2 … 1.0.10. The first two
  change only when the musician says so. An update is a finished piece of
  work that changes the app and is built for the musician to download; commits
  on the way, and pages, tests or the build alone, don't raise it. Mends
  that got 1.0.0 there stayed 1.0.0; it was released on 24 December 2026, so
  the next update is 1.0.1.
- **The build's number stays beside it** where a copy must be told from every
  other: About Kalibre ("Version 1.0.0 (Build 960)"), crash reports and songs'
  activity logs (`KALIBRE_VERSION_AND_BUILD`). It's still GitHub's own number.
- **The Mac's CFBundleVersion is the build's number.** It was 958.0.0, and the
  Mac opens songs with the newest of several copies by it; 1.0.0 there would
  have made every older build look newer.
- **A release** is a tag `v1.0.0` on `main`, "Kalibre 1.0.0". CI stops if the
  tag isn't the version in `CMakeLists.txt`. The Start Screen (0230) reads
  those tags and compares versions number by number. Tags `build-N` are gone;
  none was ever made.

## The two numberings

| When | Numbered |
| --- | --- |
| To 25 November 2026 | 0.1.0 |
| 25 to 30 November 2026 | **early 1.0.0 to 1.9.0** (0136, 0145) |
| 30 November to 24 December 2026 | Build N (0151) |
| From 24 December 2026 | **1.0.0 and on** (this record) |

- No release or tag ever had an early number, so nothing to download can be
  mistaken for the new ones.
- `docs/CHANGES.md` heads the old ones "Early 1.0.0" to "Early 1.9.0"; the
  records from then say so at their top.
- An activity log or a crash report from then says a version with no build;
  from now on there's always a build beside it.
- A song file's own format number is apart from all of these
  (`ProjectFile.h`), and hasn't changed.

This replaces 0151's numbering, but for the build's number itself.

## Consequences

An update without a raised number and its lines in CHANGES.md isn't finished.
Tested: the version is three numbers, 1.0.0 or later; About says it and the
build; which of two versions is newer (1.0.10 after 1.0.9); and which tags are
taken for a release.
