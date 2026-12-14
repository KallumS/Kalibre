# Threads, timers and messages (`kf::Thread`, `kf::Timer`, `kf::messages`)

**In one sentence:** the work Kalibre does beside the window (scanning
plug-ins, reading the library, saving), the ticks that keep the window up
to date (meters, the playhead, 10 times a second or more), and the
messages that bring results back to the window's thread, the way JUCE did
them.

**Status:** Kalibre's own, no JUCE (0194, layer 4 of stage 3); built and
proved against JUCE's `Thread`, `Timer`, `AsyncUpdater`,
`ChangeBroadcaster` and `MessageManager::callAsync`. Since 0199 layer 6
every thread of Kalibre's is one of these (the graph's audio workers too,
started real-time as JUCE's were), and its two thread pools and its weak
references are its own.
**Code:** `Source/Framework/Threads.*`, `Source/Framework/WeakReference.h`, `Source/Framework/Messages.*`,
`Source/App/MessageLoop.*` · **Tests:** `Tests/Framework/TestThreads.cpp`,
`Tests/App/TestOwnThreads.cpp` · **Decision:** 0194

## What it does

- **`kf::Thread`**: a thread with a name and a priority. Its `run()` is
  overridden, and it's stopped by asking: `threadShouldExit()` turns true,
  then `stopThread` waits. It has the same calls and the same answers as
  JUCE's: `startThread` says no if it's already running, and
  `isThreadRunning` is true from the start until `run()` returns. If the
  thread still hasn't finished when the wait is up, it's stopped by force,
  as JUCE's was. `Thread::launch` runs a function once on a thread of its
  own. `kf::WaitableEvent` lets one waiting thread through each time it's
  signalled, or every one until it's reset.
- **`startRealtimeThread`** (0199, layer 6): a thread for audio, started as
  JUCE's: see "Each system". If the system won't make it real-time it
  isn't started, and the caller starts an ordinary one (the graph's
  workers then ask for the highest priority).
- **`kf::ThreadPool`** (0199, layer 6): a few threads running jobs in the
  order given; `removeAllJobs` drops those not begun and waits for those
  running (asked to stop with `currentJobShouldExit()`, if told to
  interrupt them). Going, it waits for a running job however long it takes,
  where JUCE's gave up after five seconds and stopped its threads by force.
  Kalibre's sound previews and its warped audio are made on these.
- **`kf::WeakReference`** (0199, layer 6): a pointer that's null once its
  object has gone, for a message about an object that may be gone when it
  runs (`KF_DECLARE_WEAK_REFERENCEABLE`). Better than JUCE's: one may be
  made from any thread (a CLAP plug-in's audio thread asks for callbacks).
- **`kf::messages::post`**: a function run on the message thread (the
  window's), after everything already queued, as JUCE's
  `MessageManager::callAsync`.
- **`kf::Timer`**: calls back on the message thread every so many
  milliseconds. JUCE's timer thread is kept step for step: one thread
  counts down every timer, and when the first is due it posts one message
  that calls every due timer, soonest first, for up to 100 ms. A message
  thread held up doesn't make a burst of catching-up calls afterwards: each
  timer is called once and starts its count again. `callAfterDelay` calls
  a function once.
- **`kf::AsyncUpdater`**: asked from any thread any number of times,
  `handleAsyncUpdate` runs once on the message thread. It runs where it
  was first asked for among the other messages.
- **`kf::ChangeBroadcaster`**: tells each of its listeners on the message
  thread, in the order they were added. A listener removed during the call
  isn't called if it hadn't been yet, and one added during it waits for the
  next.

**The message loop is still JUCE's.** Until Kalibre has a window of its own
(a later stage), JUCE runs the message thread. Each program hands it to kf
at the start (`kal::useJuceMessageLoop()`, in the app's `initialise`, the
app tests, KalibreRender and KalibreBench). Each of kf's messages becomes
one of JUCE's, so messages from both run in exactly the order they were
posted. Without it (the core tests), kf runs a loop of its own on the
thread that calls `kf::messages::runDispatchLoopUntil`.

## How to use it

```cpp
struct Scanner final : kf::Thread
{
    Scanner() : kf::Thread ("Kalibre: library scan") {}
    ~Scanner() override { stopThread (4000); }
    void run() override
    {
        while (! threadShouldExit())
        {
            auto found = scanOneFolder();
            kf::messages::post ([found] { browser.add (found); });   // back on the window's thread
        }
    }
};

struct Meters final : kf::Timer
{
    Meters() { startTimerHz (30); }
    ~Meters() override { stopTimer(); }
    void timerCallback() override { repaintMeters(); }
};
```

Stop a thread in the destructor of its own class: by the time `kf::Thread`'s
destructor runs, the class's members are gone. The same goes for a timer
whose callback uses its class's members.

## Threads

- `post`, `startTimer`, `stopTimer`, `triggerAsyncUpdate` and
  `sendChangeMessage`: any thread.
- Listeners added or removed, and callbacks: the message thread.
- **Not for the audio thread.** Posting makes a function, which allocates
  memory, as JUCE's did.

## Each system

| | The Mac | Windows | Linux |
| --- | --- | --- | --- |
| Priorities (highest, high, normal, low, background) | the thread's quality of service: user-interactive, user-initiated, default, utility, background | `SetThreadPriority`: time-critical, highest, normal, lowest, idle | none: every thread gets the system's default, as with JUCE |
| Names (in a debugger, a crash report, Activity Monitor) | `pthread_setname_np`, up to 63 bytes | `SetThreadDescription` (better: JUCE named threads only in a debug build) | `pthread_setname_np`, cut to 15 bytes (better: JUCE's longer names were refused, so not shown) |
| Stopped by force | `pthread_cancel` | `TerminateThread` | `pthread_cancel` (glibc unwinds the thread) |
| A short sleep | `sleep_for` | under 10 ms, a wait on an event (more accurate than `Sleep`), as JUCE's | `sleep_for` |
| A real-time thread | a time-constraint policy, its computation 10 ms unless told (50 ms at most, tried again if refused), at the default quality of service | time-critical, and the whole program raised to real-time priority (Windows gives high unless allowed more), as JUCE's | the round-robin scheduler, priority 0 to 10 spread over the system's range; refused without the right, as JUCE's |

Locks are Kalibre's own too: [locks.md](locks.md).

## Switches and settings

None, as with `kf::String`: a file moved over uses these for good, after
the proof below.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| "kf: the thread "…" didn't stop within … ms, so it's stopped by force" on stderr | Its `run()` didn't look at `threadShouldExit()` (or `wait` with a timeout) often enough | Look more often; a long job checks between steps. Stopping by force can leave a lock held, as with JUCE's |
| A timer that stops coming, or a crash in `timerCallback` after its window closed | The timer wasn't stopped in its class's destructor | `stopTimer()` in the destructor |
| A message posted while Kalibre quits never runs | The message loop has ended: `post` says false | Expected; nothing to do |
| Timers tick less often than asked when the window is busy | The message thread is held up; each timer is called once when it's free, not as many times as it missed, as JUCE's | Do the slow work on a thread |

Only stopping a thread by force writes anything, to stderr.

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Start, stop, running, asked to stop, ids, at every priority; the system's own priority and name of the thread | "threads (0194, layer 4): kf::Thread answers as JUCE's Thread does, at every priority, with the system's own priority and name" | passes | passes: the same priority as the system reports it, the same name, the same thread id as JUCE gives |
| Events waited on, timed out, signalled, reset | "threads (0194, layer 4): an event waited on…" | passes | passes |
| Messages from several threads, kf's and JUCE's interleaved | "messages (0194, layer 4): posted by kf and by JUCE from several threads at once…" (1,600 messages) | passes | passes: on JUCE's message thread, each thread's in the order posted |
| Timers every 1, 10, 16, 33, 40, 100 and 250 ms, side by side for 3 s | "timers (0194, layer 4): kf's timers, beside JUCE's, are called as often and as on time…" | e.g. every 10 ms: 294 times, 10.0 ms apart | 293 times, 10.1 ms apart (on this Mac; every rate within a few calls) |
| Catching up after the message thread is held for 300 ms | "timers (0194, layer 4): after the message thread is held up…" | 3 calls in the next 40 ms | 4: once each, no burst |
| Started from another thread, restarted and stopped in a callback, `callAfterDelay` | "timers (0194, layer 4): started from another thread…" | passes | passes: the same calls in the same order |
| An async update's place among messages, once; cancelled; handled now | "messages (0194, layer 4): an async update comes where it was first asked for…" | passes | passes |
| Change messages through listeners added and removed during the call | "messages (0194, layer 4): change messages reach the same listeners in the same order…" | passes | passes |
| A thread that won't stop | "threads: a thread that won't stop is stopped by force…" (core test) | stopped by force | the same, and says so |
| Real-time threads, five sets of options (the graph's workers' among them) | "threads (0199, layer 6): a real-time thread of Kalibre's own is what JUCE's is to the system…" | on this Mac: computation 10 ms, 2 ms with a 2.9 ms period, 50 ms when 60 is refused | the same, to the tick |
| A thread pool: order, dropped jobs, waits, asked to stop, going | "threads (0199, layer 6): Kalibre's own thread pool runs, drops and waits…" | 22 jobs run, the same waits | the same |
| Weak references: found, gone, cleared, copies; made on 8 threads at once | "threads (0199, layer 6): Kalibre's own weak reference…" | passes | passes (80,000 made at once) |

## Measures

Not yet: a measure comes when files use them (layer 6). The timer
comparison above is its own measure of how on time they are.

## History

- 12 December 2026: built and proved against JUCE's (0194, layer 4).
- 14 December 2026: Kalibre's last threads on JUCE's moved here (0199,
  layer 6): the library scanner, the agents' server, the browser's and the
  Articulation Manager's background reads, and three waits (a plug-in
  apart, AU hosting). Left on JUCE's: the graph's audio workers (their
  real-time priority) and two thread pools.
- 14 December 2026 (0199, layer 6): real-time threads, the thread pool and
  the weak reference; the graph's audio workers, the sound previews, warped
  audio and CLAP's messages moved onto them. No JUCE thread is left in
  Kalibre's code.
