# Other programs and libraries (`kf::ChildProcess`, `kf::DynamicLibrary`, `kf::openDocument`)

**In one sentence:** running another program and reading what it says,
opening a plug-in's library and finding its calls, and opening a file or a
web page in the app the system chooses, as JUCE did.

**Status:** Kalibre's own, no JUCE (0199, layer 6, its fifth piece); proved
against JUCE's `ChildProcess` and `DynamicLibrary`; CLAP, LADSPA and LV2's
windows open their libraries with it, Help > Kalibre on GitHub and DAW
Battle Pass's `CF_ShellExecute` open with it.
**Code:** `Source/Framework/Programs.h`, `Programs.cpp` · **Tests:** "stage 6
(0199, layer 6): kf's ChildProcess runs programs as JUCE's…", "…kf's
DynamicLibrary opens a system library…" (`Tests/App/TestOwnNetwork.cpp`),
"clap hosting", "own LADSPA", "own LV2", "battle pass" · **Decision:** 0199

## What it does

- `kf::ChildProcess`: starts a program (a command line, or its words one
  by one), reads what it prints (its output, its errors, or both), waits for
  it, gives its exit code, ends it.
- `kf::DynamicLibrary`: opens a library (a `.clap`'s, a LADSPA `.so`, an
  LV2 window's), finds a call in it by name, closes it.
- `kf::openDocument`: a file in its app, a folder in the Finder, File
  Explorer or the file manager, a web address in the browser.
  `kf::linuxOpenCommand` is what Linux runs for it (`xdg-open`, then the
  browsers JUCE tried).

They replaced JUCE's `DynamicLibrary` (CLAP), `File::startAsProcess` (DAW
Battle Pass) and the opening inside `URL::launchInDefaultBrowser`
([url.md](url.md)). Kalibre's own code doesn't use `ChildProcess` today; it's
there for the tools and tests that did and will.

## How to use it

```cpp
kf::ChildProcess p;
if (p.start (std::vector<kf::String> { "/bin/echo", "hello" }))
    auto said = p.readAllProcessOutput();         // waits for it to end
p.getExitCode();

kf::DynamicLibrary lib;
if (lib.open (path))                                // RTLD_LOCAL | RTLD_NOW; "" the program itself
    auto entry = lib.getFunction ("clap_entry");    // nullptr if it isn't there

kf::openDocument (file.getFullPathName());          // false if the system couldn't
```

`start` false when the program couldn't be started (on the Mac and Linux, a
program that isn't there starts and ends at once with exit code 255, as
JUCE's). `ChildProcess::tokens` splits a command line as JUCE's
`StringArray::fromTokens (command, true)`.

## Threads

Any thread, one at a time for each object. `readProcessOutput` and
`waitForProcessToFinish` wait; not for the audio thread or the message
thread when the program may take long.

## Each system

| | Mac | Windows | Linux |
| --- | --- | --- | --- |
| Starting | `fork`, `execvp`; output through a pipe | `CreateProcessW`, no window; output through a pipe | `fork`, `execvp` |
| Ending | `SIGKILL` | `TerminateProcess` | `SIGKILL` |
| Libraries | `dlopen` | `LoadLibraryW` | `dlopen` |
| Opening a file or page | `NSWorkspace openURL` (a file there by its path, anything else as an address) | `ShellExecuteW` | `sh -c` with `linuxOpenCommand`, apart from Kalibre (`setsid`) |

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A CLAP isn't listed | Its library didn't open, or has no `clap_entry` | Plug-in Manager says why; check the file is for this system |
| Help > Kalibre on GitHub does nothing on Linux | None of `xdg-open` or the browsers it tries is there | Install `xdg-utils` |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/network/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| What a program prints, its errors, both, 100,000 bytes, read in parts | "stage 6 (0199, layer 6): kf's ChildProcess runs programs as JUCE's: …" | passes | passes |
| Exit codes, while running, killed, a program that isn't there | the same test | passes | passes (JUCE's sets a code read twice to 0; Kalibre's keeps it) |
| A command's words, 20,000 by chance (quotes, tabs, broken bytes) | the same test | passes | passes |
| A system library opened, a call found and called, one not there, closed | "stage 6 (0199, layer 6): kf's DynamicLibrary opens a system library, finds its calls and closes it as JUCE's" | passes | passes |
| CLAP, LADSPA and LV2 windows' libraries | "clap hosting" (4), "own LADSPA (0199, layer 4)" (3), "own LV2 (0199, layer 4)" (15) | passes | passes |
| A file opened by DAW Battle Pass | "battle pass" (7) | passes | passes |
| What Linux runs to open a page | "stage 6 (0199, layer 6): kf::URL reads, writes, …" | (JUCE's own text) | passes |
| A web page or file opened in its app | by hand: Help > Kalibre on GitHub | passes | not tried by a test (it would open the browser) |

Since piece 8 of layer 7 (20 December), what JUCE's ChildProcess said
and answered is kept a file per system (`Tests/App/References/network/
programs-mac.txt`, a line's end written as `\n`: the programs and shell
are the system's), and a command's words as JUCE's StringArray made them
(`command-words.txt`). A system library is checked against the system
itself (`dlopen` and `dlsym`, `LoadLibrary` and `GetProcAddress`), and
against JUCE's while JUCE is here.

## Measures

None.

## History

- 15 December 2026, Build 0 (local): written and proved against JUCE's on
  this Mac (0199, layer 6, piece 5); CLAP, LADSPA, LV2's windows and DAW
  Battle Pass moved onto it. Windows' and Linux's code checked by compiling
  with stand-in headers only; CI runs them.
