# The clock and the date (`kf::time`, `kf::Time`)

**In one sentence:** how long since something happened (for the CPU
meter, MIDI timing, sync) and what the date and time are, written as
words, as JUCE's Time gave them.

**Status:** Kalibre's own, no JUCE (0199, layer 6); written and proved
against JUCE's (14 December, on the Mac); used by Kalibre's code in place of JUCE's.
**Code:** `Source/Framework/Clock.h`, `Clock.cpp` · **Tests:** "stage 6
(0199, layer 6): Kalibre's own clock and dates give JUCE's…"
(`Tests/App/TestJuceGone.cpp`) · **Decision:** 0199

## What it does

- `kf::time::msCounter()`, `msCounterHiRes()`, `ticks()`: time since the
  computer started, read from the very clocks JUCE reads (the Mac's
  `mach_absolute_time`, Linux's monotonic clock, Windows' multimedia timer
  and performance counter), so a time taken by either can be compared with
  the other while both are in Kalibre.
- `kf::time::nowMs()`, `kf::Time::now()`: the date, as milliseconds since 1970.
- `kf::Time`: a moment's year, month, day, hour and so on in the
  computer's own time zone, and its words: `toString` ("14 Dec 2026
  3:05:07pm"), `formatted` (the system's strftime, as in file names like
  "2026-12-14 150507"), `toISO8601`, `getUTCOffsetString` (the activity
  log's heading).

- `kf::Time (year, month, day, hours, minutes, seconds, ms, local)`: a
  moment made from its date and time, as JUCE's: months from 0, days and
  hours out of range carried over (the 32nd of January is the 1st of
  February), in the computer's own time zone unless asked for UTC. Zips'
  dates are read with it ([zip.md](zip.md)).

Still JUCE's, until the parts they're handed to are Kalibre's own: the
dates given to JUCE's plug-in list, and to a JSFX's JUCE mouse event (the
zip writer's are Kalibre's own since 0199, layer 6's fourth piece).

## How to use it

```cpp
#include "Clock.h"
const double start = kf::time::msCounterHiRes();
...
const double tookMs = kf::time::msCounterHiRes() - start;
const auto name = "Take " + kf::Time::now().formatted ("%Y-%m-%d %H%M%S");
```

## Threads

The clocks on any thread, the audio thread included (no allocation, no
lock). The date's words make a string: not on the audio thread.

## Each system

| | Mac | Windows | Linux |
| --- | --- | --- | --- |
| Since start-up | `mach_absolute_time` | `timeGetTime` at 1 ms (set at start, as JUCE's) and `QueryPerformanceCounter` | `clock_gettime (CLOCK_MONOTONIC)`, microseconds |
| The date | `gettimeofday` | `_ftime_s` | `gettimeofday` |
| Words | `strftime` | `wcsftime`, wide (the narrow one speaks the code page) | `strftime` |

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A file's name or a log's time reads differently from before | A format's words differ | The parity test compares 20,000 moments' words with JUCE's |
| A format gives nothing | Its words were empty (as `%p` in some languages) | JUCE's would go on growing a buffer for ever; this gives up at 64 KB and gives nothing |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/`, `Tests/App/References/streams/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Day, hour, minute, second, time zone, words, for 20,000 moments from 1900 to 2100 | the parity test | passes | passes |
| The clocks: the same ticks per second, Kalibre's reading between two of JUCE's, 2,000 times | the same test | passes | passes |
| A moment made from a date and time, out-of-range days and hours put right, local and UTC, 20,000 by chance | "stage 6 (0199, layer 6): kf::Time made from a date and time is JUCE's…" (`Tests/App/TestOwnStreams.cpp`) | passes | passes |

Since piece 8 of layer 7 (20 December), JUCE's 20,000 moments are kept
(`Tests/App/References/juce-gone/moments-…`, and the moments made from a
date and time in `Tests/App/References/streams/times-…`), a file per
system, made in one time zone of the test's own (London's rules,
`Tests/App/OneZone.h`), whatever the computer's; the ticks' sums too
(`juce-gone/ticks-…`). The clocks themselves are read against JUCE's only
while it's here; after, against the system's own clock.

## Measures

None: the same system calls as JUCE's.

## History

- 14 December 2026: made (0199, layer 6, its second piece), and Kalibre's
  code moved onto it: the CPU meter, MIDI and sync timing, the plug-in
  helpers, Lua tools, backups' and takes' names, the activity log, the
  benchmark (about 90 places).
- 15 December 2026: a moment made from its date and time (`kf::Time (year, month, …)`), JUCE's to the millisecond, for zips' dates (0199, layer 6, its fourth piece).
