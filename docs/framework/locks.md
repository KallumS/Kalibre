# Locks and the lock-free queue (`kf::CriticalSection`, `kf::SpinLock`, `kf::ScopedLock`, `kf::AbstractFifo`)

**In one sentence:** how Kalibre keeps two threads from changing the same
thing at once (locks), and how the audio thread hands numbers to another
thread without ever waiting (the lock-free queue), made as JUCE made them.

**Status:** Kalibre's own, no JUCE (0199, layer 6, its third piece); used
throughout in place of JUCE's (85 places), JUCE plug-ins' own locks
included, held by Kalibre's scoped locks.
**Code:** `Source/Framework/Locks.h`, `Locks.cpp` · **Tests:** "stage 6
(0199, layer 6): Kalibre's own lock-free queue…" and "…Kalibre's own locks
keep threads apart…" (`Tests/App/TestJuceGone.cpp`) · **Decision:** 0199

## What it does

- `CriticalSection`: a lock the thread holding it may take again. Made
  from the system's own, as JUCE's: on the Mac and Linux a thread waiting
  for it lends its priority to the one holding it (so a slow thread
  holding it isn't left behind while the audio thread waits); on Windows a
  `CRITICAL_SECTION`.
- `SpinLock`: one number swapped, for the shortest holds; 20 tries, then
  it yields between tries. Not taken again by its holder.
- `ScopedLock`, `ScopedUnlock`, `ScopedTryLock`: hold a lock for a block.
  They take any lock with `enter`, `tryEnter` and `exit`, Kalibre's or
  JUCE's (a JUCE plug-in's own lock, until those plug-ins go).
- `ScopedValueSetter` (0199 layer 7): a value set for a block and put
  back after (as it was when set, or to the value given), as JUCE's: the
  hosts' "resizing now" flags.
- `AbstractFifo`: where one writer and one reader may use a ring of
  places, JUCE's sums to the letter. Holds no data; never waits.

## How to use it

```cpp
#include "Locks.h"
kf::CriticalSection lock;
{ const kf::ScopedLock sl (lock); ... }
// On the audio thread, only ever try:
const kf::ScopedTryLock tl (lock);
if (! tl.isLocked()) return;
```

## Threads

The audio thread may only try a lock (`ScopedTryLock`) or take a spin lock
held for a few instructions; the queue it may use freely.

## Each system

| | Mac and Linux | Windows |
| --- | --- | --- |
| `CriticalSection` | a recursive pthread mutex, priority inheritance | `CRITICAL_SECTION` |
| `SpinLock`'s yield | `sched_yield` | `Sleep (0)` (JUCE's; Kalibre's own `Thread::yield` uses `SwitchToThread`) |

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Clicks or dropouts while a window changes something | The audio thread waited for a lock | Make its side a `ScopedTryLock`, or hand the change over with `Swap` or the queue |
| Kalibre stops answering | Two locks taken in opposite orders on two threads | Take them in one order everywhere |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The queue's places after 140,000 random writes, reads, resets and sizes | the queue test | passes | passes |
| One writer and one reader on two threads, 2,000,000 numbers | the same test | — | passes |
| Taken again by the holder, not by another; spin lock not twice; tries; JUCE's locks in Kalibre's scoped locks | the locks test | passes | passes |

Since piece 8 of layer 7 (20 December), JUCE's queue places are kept
(`Tests/App/References/juce-gone/fifo.txt`); JUCE's own lock in Kalibre's
scoped locks is tried only while JUCE is here.

## Measures

None: the same system calls as JUCE's.

## History

- 14 December 2026: made (0199, layer 6, its third piece), and Kalibre's
  code moved onto it: the engine's devices' locks (the audio thread only
  tries them), the built-in instruments' and AU hosting's spin locks, the
  recording, CLAP and network MIDI queues, `Swap`'s queue.
- 17 December 2026: `ScopedValueSetter`, JUCE's, for the VST3 and CLAP
  hosts (0199 layer 7, piece 5c); a core test ("locks (0199, layer 7,
  piece 5c): a value set for a scope is put back after…").
- 21 December 2026 (0201): `AbstractFifo` written again for Kalibre, from
  what it must do, not after JUCE's code; the same places after the same
  random writes and reads (its test passes unchanged; network MIDI's, which
  uses it, runs on Windows and Linux only, on CI).
