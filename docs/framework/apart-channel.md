# The channel between processes (`kf::apart`)

**In one sentence:** how Kalibre and a helper process hand a block of sound
back and forth, fast enough for every block, without Kalibre ever waiting
on a helper that has crashed or hung.

**Status:** Kalibre's own, no JUCE. Layer 1 of stage 1; nothing in Kalibre
uses it yet (layer 2, the plug-in's stand-in, will).
**Code:** `Source/Framework/Apart.h`, `Apart.cpp` (the `KalibreFramework`
library) · **Tests:** `Tests/Framework/TestApart.cpp` (in `KalibreTests`,
the core tests, which run on all three systems) · **Decision:** 0192

## What it does

Stage 1 puts each plug-in in a helper process of its own
([plugins-apart.md](plugins-apart.md)). For every block of sound, Kalibre
has to give the plug-in its input and get its output back within the
block's time: 1.33 ms at 64 samples. This is the part that does that:

1. Kalibre writes the block into memory both processes see (`Memory`).
2. It **rings** the helper's doorbell and waits for the answer
   (`Caller::call`).
3. The helper, woken (`Answerer::next`), plays the block and writes the
   result back into the same memory, then rings Kalibre's doorbell
   (`Answerer::answered`).
4. Kalibre reads the answer, or, if it hasn't come by the **deadline**,
   gives up on it for this block (`Late`) and plays silence for that
   plug-in. If the helper has gone, crashed or quit, Kalibre hears it at
   once (`Gone`), not at the deadline.

Every call has a number. The helper writes the number it's answering, so
an answer that comes too late is never taken for the next block's.

A side is rung only when it's asleep: each says so in the header
(`helperAsleep`, `kalibreAsleep`) before it sleeps, then looks once more,
so a call or answer written meanwhile is never missed. On the Mac (14.4
on) the helper sleeps on the call's number itself
(`os_sync_wait_on_address`) and Kalibre wakes it there, which costs Kalibre
less than a socket's ring; the doorbell is still watched for Kalibre going.

## How to use it

```cpp
using namespace kf::apart;
std::string error;

// Kalibre's side, off the audio thread:
Memory memory = Memory::create (sizeof (Header) + payloadBytes, error);
Doorbell toHelper = Doorbell::create (error), toKalibre = Doorbell::create (error);
new (memory.data()) Header();
Helper helper = Helper::start (thisProgram(), { "--some-helper-flag", "…" }, memory, toHelper, toKalibre, error);
Caller caller (memory, toHelper, toKalibre);
caller.waitForHelper (10'000'000);              // up to 10 s for it to start

// On the audio thread, each block:
write the block into payloadOf (memory);
switch (caller.call (deadlineMicros))
{
    case Caller::Result::Answered: read the answer; break;
    case Caller::Result::Late:     silence this block; count it late; break;
    case Caller::Result::Gone:     silence from now on; tell the message thread; break;
}

// Several lines to one helper (plug-ins apart has two: sound and control),
// each its own memory and doorbells, so they never wait for each other:
Helper helper = Helper::start (thisProgram(), { "--some-helper-flag" },
                               { { &sound, &soundToHelper, &soundToKalibre },
                                 { &control, &controlToHelper, &controlToKalibre } }, error);
// and in the helper, line i of n: handedOver (args, i, n). On Mac and Linux
// line i's handles are 3 + 3i, 4 + 3i, 5 + 3i; on Windows, the last 3n + 1 arguments.

// The helper's side (its main):
auto handed = handedOver (args);
Memory memory = Memory::adopt (handed.memory, bytes, error);
Doorbell toHelper = Doorbell::adoptWaiting (handed.toHelper, handed.kalibre);
Doorbell toKalibre = Doorbell::adoptRinging (handed.toKalibre);
Answerer answerer (memory, toHelper, toKalibre);
makeRealtime (periodMicros);
answerer.ready();
while (answerer.next() == Answerer::Next::Call) { play the block; answerer.answered(); }
```

The helper ends when `next()` says `Stop` (Kalibre asked, `askToStop`) or
`Gone` (Kalibre has gone: a helper never outlives Kalibre).

## Threads

- `Caller::call`, `Answerer::next`, `Answerer::answered` and
  `Doorbell::ring` are for the audio thread and the helper's playing
  thread: no allocation, no locks. `call` spins for its first 20 us (an
  answer often comes that fast), then waits in the system with a timeout,
  never past the deadline.
- Making `Memory`, `Doorbell` and `Helper`, `waitForHelper`, and
  `Helper::running`, `stop` and `exitCode` are for any other thread.
- One `Caller` per helper, used from one thread at a time.

## Each system

| | Mac | Linux | Windows |
| --- | --- | --- | --- |
| Memory | `shm_open`, its name removed at once (nothing left after a crash) | the same | an unnamed file mapping, inherited |
| Doorbells | a pair of connected sockets (a ring to a gone process can't raise SIGPIPE); `SO_NOSIGPIPE` | the same; `MSG_NOSIGNAL` | an auto-reset event; the other process's handle waited on too, for `Gone` |
| Waiting | a kqueue on the doorbell, timed to the microsecond; it can wake ~350 us late when nothing rings, so under 400 us left `call` yields and looks again. (Until layer 5, `poll`, in whole milliseconds: a waiting thread spun most of each call.) | `ppoll`, to the microsecond | `WaitForMultipleObjects` with a high-resolution waitable timer (Windows 10 1803 on), within a millisecond: under 1 ms left, `call` yields and looks again. Without that timer, the tick (up to 16 ms), as before layer 5 |
| While waiting | `call` first runs `whileWaiting` (set by Kalibre's graph for its threads) while it has something to do: another part of the song, perhaps another helper's call, up to 16 deep (layer 5) | the same | the same |
| Starting the helper | `posix_spawn`; descriptors 3, 4, 5; every other descriptor closed (`POSIX_SPAWN_CLOEXEC_DEFAULT`) | `posix_spawn`; 3, 4, 5 (others marked close-on-exec stay closed; JUCE's own may not be) | `CreateProcess`; the handles' numbers, and Kalibre's own process, last on its command line |
| Hearing Kalibre has gone (in the helper) | its doorbell's socket closes | the same | Kalibre's process handle is signalled |
| `makeRealtime` | a time-constraint policy, as Core Audio's threads | `SCHED_FIFO`, if allowed | time-critical priority |

## Switches and settings

None yet: nothing uses it. Layer 2 adds `KALIBRE_PLUGINS_APART`
([plugins-apart.md](plugins-apart.md)).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A plug-in apart goes silent now and then, its track's load shows late blocks | Its answers miss the deadline: the plug-in is too slow for the block, or the helper's thread isn't real-time | Is `makeRealtime` called in the helper, and did it return true? A bigger block size? The round trip itself is measured by the tests (below) |
| A plug-in apart is silent for good, the message line says it stopped | Its helper has gone (`Gone`): it crashed or was ended | Its crash report (`Crash Reports`, named after the plug-in); Load Again starts a new one |
| A helper is left running after Kalibre quit | The helper isn't waiting on its doorbell, or (Windows) wasn't given Kalibre's process | Every helper's loop must be `Answerer::next()`; on Windows, `handedOver` reads four numbers |
| "shared memory couldn't be made: …" | The system's limit on shared memory or descriptors (hundreds of plug-ins, each with 3) | `ulimit -n` on the Mac and Linux; how many helpers are running |
| On Linux, `this thread real-time: no (refused)` in the tests | The user isn't allowed real-time threads (no `rtprio` in `/etc/security/limits.conf`) | Real-time audio on Linux needs it anyway (JACK's set-up gives it) |

## Measures

The test "with both threads real-time" times a call and its answer, one
every 1.33 ms as when playing at 64 samples, 3,000 times, and prints it. On
the musician's Mac (M1, 11 December 2026):

| | Half under | 99 in 100 under | Slowest |
| --- | ---: | ---: | ---: |
| Back to back, the helper still awake | 1 us | 1 us | |
| Once a block, both threads ordinary | 41 us | 339 us | 1,052 us |
| **Once a block, both threads real-time** (as when playing) | **29 us** | **78 us** | **114 us** |
| The same, a second run | 33 us | 85 us | 124 us |

So a plug-in apart costs about 2% of a 64-sample block, at worst 9%, on
top of what the plug-in itself takes. Without real-time threads the
slowest was nearly a whole block: the helper's thread must be real-time.
CI prints the same lines for Windows and Linux in the core tests' log.

## Parity with JUCE

Nothing of JUCE's is replaced here: this is new. Its parity is the stand-in's
([plugins-apart.md](plugins-apart.md)).

## History

- 11 December 2026: made (0192): memory, doorbells, the helper, numbered
  calls; tested answering, crashing, hanging, answering late and Kalibre
  going, on the Mac; real-time threads added after the first measures.
- 12 December 2026: a side rung only when asleep (the header's version 2);
  on the Mac a helper woken on its call's number (plugins-apart.md, Speed).
- 12 December 2026: on Linux the helper asks for no core dump
  (`PR_SET_DUMPABLE`): the system's crash reporter could take seconds writing
  one, and the doorbell stays open until it's done, so a crash was heard only
  at the call's deadline (CI: 4.9 s of 5).
