# The application and its message loop (`kf::app`)

**In one sentence:** Kalibre starting, running and quitting as a program of
its own on each system: the Dock and the Finder on the Mac, File Explorer on
Windows, the terminal on Linux, and one Kalibre open at a time.

**Status:** Kalibre's own (0199 layer 7, piece 7), in place of JUCE's
`JUCEApplication` and `MessageManager`. The tests and the tools still run on
JUCE's loop until piece 8; the app and its helpers run on Kalibre's own.
**Code:** `Source/Framework/App.*`, `AppMac.mm`, `AppWin.cpp`, `AppLinux.cpp` ·
**Tests:** `Tests/App/TestOwnApp.cpp` · **Decision:** 0199

## What it does

A program with windows runs one *message loop* on its main thread: it waits
for what the system says (a click, a key, a window to draw, Quit from the
Dock) and for what Kalibre's other threads ask the main thread to do (a
meter to redraw, a plug-in's window to place), and does each in turn. Until
piece 7 that loop was JUCE's; kf's messages and timers rode on it
(`kal::useJuceMessageLoop`). Now each system's own loop is Kalibre's:

- **The Mac:** `NSApplication` runs, with Kalibre's delegate: Quit (the menu,
  the Dock, logging out) asks Kalibre, which asks to save first; a song
  opened from the Finder, or dropped on the Dock icon, is opened; kf's
  messages come through a run-loop source, four at a time so the system's
  own events have their turn between, as JUCE's did.
- **Windows:** a hidden window takes kf's messages, and the system's message
  pump runs them with every window's own; a click in a plug-in's own window
  gives it the keys, as JUCE did.
- **Linux:** a loop waits on what's watched: kf's messages (a socket pair),
  and any file a plug-in asks to have watched (VST3's run loop); Kalibre's
  own windows read X's connection on a thread of their own and post here.
  Ctrl+C in the terminal quits.

The app (`Main.cpp`) is a `kf::app::Application`: `initialise` starts the
engine and opens the window, `systemRequestedQuit` checks the song is saved,
`shutdown` lets everything go, `anotherInstanceStarted` opens a song handed
on. The plug-in scanner's helper and a plug-in apart's helper aren't apps:
they take the system's loop with `useSystemLoop` and hide their Dock icon.
So do the test program, KalibreRender and KalibreBench (0199 layer 7, piece
8, step e). The system's side starts once: a second `useSystemLoop` (or
`system::start`) changes nothing, as a second `ScopedJuceInitialiser_GUI`
didn't in JUCE (found by the loop's own tests, which start it themselves,
run in a test program already on it: a second start had left the first
message channel orphaned, so nothing posted ran).

## How to use it

```cpp
struct MyApp : kf::app::Application
{
    kf::String getApplicationName() override { return "Kalibre"; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void initialise (const kf::String& commandLine) override { /* open the window */ }
    void shutdown() override { /* let go */ }
    void systemRequestedQuit() override { /* ask to save, then */ kf::app::quit(); }
    void anotherInstanceStarted (const kf::String& line) override { /* open line.unquoted() */ }
};
int main (int argc, char* argv[])
{
    return kf::app::run ([] { return std::make_unique<MyApp>(); }, argc, (const char**) argv);
}

// A helper with no app:
kf::app::useSystemLoop (argc, (const char**) argv);
kf::app::setDockIconVisible (false);   // the Mac's; nothing elsewhere
for (;;) kf::messages::runDispatchLoopUntil (1000);
```

`quit()` ends the loop after the message running now; from then on
`kf::messages::post` returns false, as JUCE's did once its quit message was
posted. `kf::messages::watchFile (fd, ready)` watches a file on Linux (false
elsewhere, as JUCE's `LinuxEventLoop` was Linux's alone).

`system::messageOpen()` says whether a message is open that holds everything but
itself (the Mac's app-modal windows: a plug-in's own; always false elsewhere). The
loop still runs under it, so posts and timers do too: nothing of a plug-in's is
deleted then, and agents change nothing (0235).

## Threads

`run`, `initialise`, `shutdown`, `systemRequestedQuit` and
`anotherInstanceStarted` are on the message thread (the main one).
`quit()` may be called from any thread. Posting (`kf::messages::post`) is
any thread's; it makes the function's holder, so not the audio thread's. An
async update asked for on the audio thread posts a message made once
(`Loop::prepare`), into a list with room kept for 1,024, under a short
lock, as JUCE's did.

## Each system

The Mac's loop is AppKit's own (`[NSApp run]`); Windows' is
`GetMessage`/`DispatchMessage`; Linux's is `poll`. One Kalibre at a time: a
lock on a file in Kalibre's own folder (`Kalibre.lock`, through
`kf::folders`, so a test's copy never meets the musician's); a second copy
hands its command line to the first (the Mac: a distributed notification;
Windows: `WM_COPYDATA` to the first's hidden window) and ends. On Linux it
ends with nothing handed on, as JUCE's did (its broadcast was never
written). JUCE kept its lock in `~/Library/Caches/com.juce.locks` (the Mac)
or `/var/tmp` (Linux) and named its broadcast after the program's path;
Kalibre's are tied to its folder instead, so two copies with different
`KALIBRE_FOLDERS` can both run (the tests').

## Switches and settings

None, and no way back to JUCE's: the app has no JUCE loop left to go back
to. `KALIBRE_FOLDERS` moves the lock with everything else.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Kalibre doesn't open, or opens and closes at once | Another Kalibre holds the lock (one still quitting, or hidden) | Look for Kalibre in Activity Monitor or Task Manager; the lock is `Kalibre.lock` in Kalibre's folder |
| Quit does nothing | A question is waiting (save first?) or `systemRequestedQuit` never called `quit()` | The message line; `MainView::checkSaved` |
| A song double-clicked in the Finder doesn't open | `application:openFiles:` not reaching `anotherInstanceStarted` | Run `KalibreAppTests "kf::app"` |
| Meters or the playhead stop moving | The message loop isn't running kf's messages (a message stuck, or an exception swallowed) | A sample of the main thread (Activity Monitor > Sample Process): `kf::app::detail::runItem` |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/app/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Posted messages in order, one posted while running after what waited, an async update once, from four threads, the message thread held after what's queued, `runDispatchLoopUntil`'s time | "kf::app (0199 layer 7, piece 7): Kalibre's own message loop runs what's posted as JUCE's does…" (the same scene on both loops, line for line) | passes | passes |
| Timers as often, at 10 and 50 ms | "…kf's timers on Kalibre's own loop are called as often as this computer wakes a thread…": beside a plain thread waiting the same in the same second, and never more often than asked (JUCE's kept counts, another day's, are only told) | passes | passes |
| Nothing posted after Quit | "…once quit is asked, nothing more is posted…" | (JUCE's `MessageBase::post`) | passes |
| The command line as JUCE joined it | "…the command line is the arguments as JUCE joined them…" | — | passes |
| One Kalibre at a time | "…one Kalibre at a time: the lock in Kalibre's own folder…" (another program can't take it while it's held) | — | passes |
| A second copy's song opened by the first | "…a second copy's command line reaches the first's anotherInstanceStarted on the Mac…"; Windows by hand | — | passes on the Mac |
| A file watched on Linux | "…a file watched on the loop is read on the message thread…" (both loops) | passes | first run on CI's Linux |
| Quit from the Dock and the menu, songs opened from the Finder, Ctrl+C | by hand: "To try on the Mac" | — | to try |

Each test above but the Linux one failed with Kalibre's side broken (posts
out of order, posts taken after Quit, arguments unquoted, the lock not
taken, the loop 20 ms late to deliver, another program's broadcast taken)
and passed when restored. The built app was started on a scratch folder
(19 December): its window shown, quit in a second when asked as ⌘Q asks,
and a second copy handed on and ended at once.

## Measures

None of its own: the benchmark's frame timings (`docs/framework/benchmark.md`)
run on JUCE's loop until the tools move in piece 8.

## History

- 0199 layer 7, piece 7 (19 December 2026): made, from JUCE 9.0.5's
  `juce_ApplicationBase.cpp`, `juce_MessageManager_mac.mm`,
  `juce_MessageQueue_mac.h`, `juce_Messaging_windows.cpp` and
  `juce_Messaging_linux.cpp`; the app, the scanner's helper and a plug-in
  apart's helper moved onto it.
- 21 December 2026 (0201): `App.cpp`, `AppMac.mm`, `AppWin.cpp` and
  `AppLinux.cpp` written again for Kalibre, not after JUCE's code: the same
  queue (told once until it runs dry), four messages a turn on the Mac,
  every one at once on Windows, 100 ms of them on Linux, the same quitting
  and one copy at a time; Windows' and Linux's run and run-for are one loop
  each. The app loop's tests pass unchanged on the Mac.
