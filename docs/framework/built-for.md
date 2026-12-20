# Which system it's built for (`KF_MAC`, `KF_WINDOWS`, `KF_LINUX`)

**In one sentence:** the names Kalibre's code asks to know whether it's being
built for the Mac, Windows or Linux, and whether it's a debug build.

**Status:** Kalibre's own, no JUCE (0199, layer 7, piece 2).
**Code:** `Source/Framework/BuiltFor.h` · **Tests:** `Tests/App/TestJuceGone.cpp` ("kf's names for the system…") · **Decision:** 0199

## What it does

One `main` holds all three systems (0137, 0139): what's only one system's
code is inside `#if KF_MAC`, `#if KF_WINDOWS` or `#if KF_LINUX`. These were
JUCE's names (`JUCE_MAC`, …), which came with JUCE's headers; since layer 7
they're Kalibre's own, decided the same way, so nothing changes which code a
system builds. 69 files use them.

## How to use it

```cpp
#include "BuiltFor.h"

#if KF_MAC
    ... the Mac's own ...
#elif KF_WINDOWS
    ...
#endif
```

Each is 1 on its system and 0 elsewhere (JUCE's were left undefined
elsewhere, which `#if` reads as 0 too). `KF_BSD` is FreeBSD's and OpenBSD's,
which Kalibre doesn't build for but some code reads, as JUCE's did.
`KF_DEBUG` is 1 in a debug build. Not `Source/Core/Platform.h`: that's the
words each system uses (Option-click, the Finder), a different thing.

## Threads

None: they're settled when the code is compiled.

## Each system

As JUCE's `juce_TargetPlatform.h` decides: Windows by `_WIN32`; the Mac by
`__APPLE__`; FreeBSD and OpenBSD before Linux; Linux by `__linux__` or
`LINUX`. A debug build on the Mac is one with `DEBUG` or `_DEBUG`, or without
`NDEBUG`; elsewhere one with `_DEBUG`, again as JUCE's.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A system's code isn't built, or another system's is | The file uses `KF_…` without `#include "BuiltFor.h"` (then each reads as 0) | Include it; the test "kf's names for the system…" prints what each is |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The system, and debug or not, as JUCE's | "stage 6 (0199, layer 7): kf's names for the system and a debug build are JUCE's" (each system's CI) | passes | passes (Mac) |

## Measures

None.

## History

- 16 December 2026: made, in place of JUCE's names, by a script over 69
  files (0199, layer 7, piece 2); its test failed first with `KF_MAC` set
  wrong.
