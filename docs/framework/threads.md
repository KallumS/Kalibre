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
references are its own. Since 0199 layer 6's sixth piece every timer,
change message and async update in Kalibre's code is one of these too (76
uses of JUCE's moved: the controller, its views, the rack, the devices'
own windows, Battle Pass, the surfaces, the picture taker, the library
scanner, warped audio, plug-ins apart, the Stereo Split; none left).
**Code:** `Source/Framework/Threads.*`, `Source/Framework/Weak.h`, `Source/Framework/Messages.*` · **Tests:** `Tests/Framework/TestThreads.cpp`,
`Tests/App/TestOwnThreads.cpp`, `Tests/App/TestOwnLeftovers.cpp` · **Decision:** 0194, 0199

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
- **`kf::messages::MessageThreadLock`** (0199, layer 7): the message
  thread held still while another thread works on what's its, as JUCE's
  `MessageManagerLock`. On the message thread, or a thread already holding
  it, it holds at once (nested as deep as asked); from another thread it
  posts a message and waits until the message thread reaches it, after
  what was queued before, and the message thread runs nothing more until
  the last lock on that thread goes. Two threads asking take turns.
  `currentThreadHoldsMessageThread()` says whether this thread may touch
  the message thread's things now. The VST3 host uses it as JUCE's hosting
  did. Never make one while the message thread waits for this thread: it
  waits for ever (as JUCE's would).
- **`kf::Timer`**: calls back on the message thread every so many
  milliseconds. JUCE's timer thread is kept step for step: one thread
  counts down every timer, and when the first is due it posts one message
  that calls every due timer, soonest first, for up to 100 ms. A message
  thread held up doesn't make a burst of catching-up calls afterwards: each
  timer is called once and starts its count again. One difference, on
  purpose: a timer started (or restarted) while the thread waits is given
  back the time since the thread last counted, so its first call is never
  early; JUCE's takes that time off, and comes early when its thread was
  held back (Build 897, CI's Mac: 20 ms into a 40 ms timer). `callAfterDelay`
  calls a function once.
- **`kf::AsyncUpdater`**: asked from any thread any number of times,
  `handleAsyncUpdate` runs once on the message thread. It runs where it
  was first asked for among the other messages. On JUCE's message loop its
  message is made once, as JUCE's is, and posted again each time
  (`kf::messages::Loop::prepare`): asked for on the audio thread (a plug-in
  apart's latency, the Stereo Split's automated mode) it makes nothing
  (0199 layer 6).
- **`kf::ChangeBroadcaster`**: tells each of its listeners on the message
  thread, in the order they were added. A listener removed during the call
  isn't called if it hadn't been yet, and one added during it waits for the
  next.

**The message loop is Kalibre's own** (0199 layer 7, piece 7,
[app.md](app.md)): kf's messages and timers run on each system's own loop.
Until then JUCE ran the message thread: each program handed it to kf at
the start (`kal::useJuceMessageLoop()`), and each of kf's messages became
one of JUCE's, so messages from both ran in exactly the order they were
posted. Without a window (the core tests), kf runs a loop of its own on
the thread that calls `kf::messages::runDispatchLoopUntil`.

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
  memory, as JUCE's did. The exception, as JUCE's: `triggerAsyncUpdate`
  (and so `sendChangeMessage`) on JUCE's message loop makes nothing, its
  message made when the updater was; it takes the queue's lock, as
  JUCE's did.

## Each system

| | The Mac | Windows | Linux |
| --- | --- | --- | --- |
| Priorities (highest, high, normal, low, background) | the thread's quality of service: user-interactive, user-initiated, default, utility, background | `SetThreadPriority`: time-critical, highest, normal, lowest, idle | none: every thread gets the system's default, as with JUCE |
| Names (in a debugger, a crash report, Activity Monitor) | `pthread_setname_np`, up to 63 bytes | `SetThreadDescription` (better: JUCE named threads only in a debug build) | `pthread_setname_np`, cut to 15 bytes (better: JUCE's longer names were refused, so not shown) |
| Stopped by force | `pthread_cancel` | `TerminateThread` | `pthread_cancel` (glibc unwinds the thread; waited for, a second at most, so what it held is let go before `stopThread` returns) |
| A short sleep | `sleep_for` | under 10 ms, a wait on an event (more accurate than `Sleep`), as JUCE's | `sleep_for`; under the thread checker only, naps of 1 ms at most, as the checker loses a thread cancelled inside a sleep and then reports races that aren't there |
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

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/leftovers/`, `Tests/App/References/threads/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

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
| A timer's first call after its interval, at 10, 33, 41, 50, 100, 250 and 500 ms (with other timers running, as in the app) | "stage 6 (0199, layer 6): a timer's first call comes after its interval, as JUCE's does…" | the yardstick (on its own JUCE's can come up to 100 ms early: its thread counts a new timer down from its last wake) | passes: within 20 ms of JUCE's, and no more than 2 ms early (whole milliseconds, as JUCE counts) |
| Timers due together: their order through a stop and a restart in a callback, a timer started from one | "…timers due together come in the order JUCE's do…" | passes | passes |
| Started and stopped from another thread | "…a timer started and stopped from another thread…" | passes | passes: called on the message thread, none after it's stopped |
| Every rate (−3 to 2,100 a second) and length asked | "…a timer's interval is JUCE's for every rate and length asked…" | passes | passes: the same intervals |
| Change messages folded: many sent, sent at once, dispatched now, with no one listening, a listener gone, from 4 threads at once | "…change messages are folded into one call as JUCE's are…" | passes | passes |
| An async update handled now, cancelled, asked for during its call and from another thread, gone while asked for | "…an async update handled now, cancelled…" | passes | passes |
| Kalibre's own classes on these, none on JUCE's; the controller's change messages folded | "…Kalibre's timers, change messages and async updates are its own…" | — | passes |
| The message thread held from it and from other threads: at once on it, after what's queued, nested, what's posted meanwhile run after, two threads in turn | "messages (0199, layer 7, piece 5c): Kalibre's own lock of the message thread holds it as JUCE's MessageManagerLock does…" (14 steps, JUCE's written out) | passes | the same steps, in the same order |
| Weak references: found, gone, cleared, copies; made on 8 threads at once | "threads (0199, layer 6): Kalibre's own weak reference…" | passes | passes (80,000 made at once) |

Since piece 8 of layer 7 (20 December), each side tells its own story
and JUCE's is kept whole (`Tests/App/References/threads/`): a thread at
each priority and the real-time threads a file per system (the system
says what it is), events, change messages, the pool and weak references
one file for all. Where JUCE's was written out in the test (the lock's
14 steps, the timers' orders, an async update's place) it's checked as
written. How often and how on time a timer is called is the machine's
own: Kalibre's checked against the rate asked (within an eighth, or 3
calls; 1 ms timers at least half as often as asked), and beside JUCE's
while it was here. Messages from several threads were Kalibre's and
JUCE's mixed while JUCE was here; Kalibre's alone now.

The timers' first calls, their order and their calls from other threads
are held to what JUCE's always did (never early, A then C, B never, E once
after D) (and to JUCE's live beside them while JUCE was here); every rate's
interval is kept (`Tests/App/References/leftovers/timer-intervals.txt`),
since 20 December.

## Measures

Not yet: a measure comes when files use them (layer 6). The timer
comparison above is its own measure of how on time they are.

## History

- 17 December 2026: `kf::messages::MessageThreadLock` and
  `currentThreadHoldsMessageThread` (0199 layer 7, piece 5c), JUCE's
  MessageManagerLock ported step for step, for the VST3 host.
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
- 15 December 2026 (0199, layer 6, piece 6): Kalibre's last JUCE timers,
  change messages and async updates moved here (`Timer` 19 uses,
  `ChangeBroadcaster` 36, `ChangeListener` 17, `AsyncUpdater` 4; none left);
  an async update's message made once on JUCE's loop, as JUCE's; seven
  tests against JUCE's, each failing first on a deliberate break.
- 16 December 2026: a timer started while the thread is held back is never
  early (0199 layer 7), from a test that holds the message thread 120 ms
  and starts a 40 ms timer 100 ms in: it failed first (21 ms, as JUCE's 20).
- 21 December 2026 (0201): `Messages.cpp` written again for Kalibre, not
  after JUCE's code: the same queue, held thread, updates, change messages
  and timers. The timer queue's two shuffles are now one `settle` (the
  queue is always in order, so it moves only one way); every message, timer
  and lock test passes unchanged.
- 21 December 2026 (0201): the real-time part of `Threads.cpp` written again
  for Kalibre, not after JUCE's code: the Mac's time-constraint policy with
  the same times, Linux's round-robin priority and Windows' real-time class
  as before; the real-time, multi-core and helper workgroup tests pass
  unchanged.
