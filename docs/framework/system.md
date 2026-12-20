# The computer's details (`kf::system`)

**In one sentence:** what Kalibre asks about the computer (the system's
name and version, the processor, the computer's name, how many processors
and cores, environment variables such as `KALIBRE_PLUGINS_APART`), worded
as JUCE's SystemStats gave it.

**Status:** Kalibre's own, no JUCE (0199, layer 6); written and proved
against JUCE's (14 December, on the Mac); used by Kalibre's code in place of JUCE's.
**Code:** `Source/Framework/System.h`, `System.cpp` · **Tests:** "stage 6
(0199, layer 6): Kalibre's own computer details give JUCE's words…"
(`Tests/App/TestJuceGone.cpp`) · **Decision:** 0199

## What it does

`operatingSystemName()` ("Mac OSX 26.2", "Windows 11", "Linux"),
`cpuModel()`, `computerName()`, `numCpus()`, `numPhysicalCpus()`,
`environment (name, otherwise)`. Each is read where JUCE's read it, so what
Kalibre shows or keeps (crash reports, the benchmark's notes, the number of
the graph's threads) reads as before.

## How to use it

```cpp
#include "System.h"
if (kf::system::environment ("KALIBRE_PLUGINS_APART") == "on") ...
const int threads = kf::system::numCpus();
```

## Threads

Any thread but the audio thread (they make strings). The counts are found
once and kept.

## Each system

| | Mac | Windows | Linux |
| --- | --- | --- | --- |
| System | SystemVersion.plist's ProductVersion | `RtlGetVersion` | "Linux" |
| Processor | `machdep.cpu.brand_string` | CPUID on Intel and AMD; the registry on Arm | /proc/cpuinfo's "model name" |
| Computer | `gethostname`, without ".local" | `GetComputerNameExW` | `gethostname` |
| Counts | `hw.activecpu`, `hw.physicalcpu` | `GetNativeSystemInfo`, the processor cores | /proc/cpuinfo |
| Environment | `getenv` | `GetEnvironmentVariableW` (empty counts as not set, as JUCE's) | `getenv` |

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A switch such as `KALIBRE_PLUGINS_APART=on` seems ignored | The program was started without it | Set it in the same terminal that starts Kalibre |
| The processor is blank on Linux | Arm's /proc/cpuinfo has no "model name" (JUCE's was blank too) | Nothing: it's only shown in reports |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Every answer, and environment variables set, empty, unset and non-English | the parity test | passes | passes |

Since piece 8 of layer 7 (20 December), this computer's answers are asked of
JUCE only while it's here (they can't be kept: each computer's are its
own); after, the test checks what any computer's must be, and the
environment variables against JUCE's rule as its source gives it.

## Measures

None.

## History

- 14 December 2026: made (0199, layer 6, its second piece), and Kalibre's
  code moved onto it: every `KALIBRE_…` switch, CLAP's paths, the graph's
  core count, network MIDI's name, the benchmark.
