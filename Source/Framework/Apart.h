/*
    kf::apart - the channel between Kalibre and a helper process (decision
    0192, layer 1 of stage 1). docs/framework/apart-channel.md explains it in
    full, with what to do when it goes wrong.

    Stage 1 runs each plug-in in a helper process, so a plug-in's crash is
    the helper's, not Kalibre's. For every block of sound the two processes
    meet here:

        Kalibre (the audio thread)              the helper
        -------------------------               ----------
        writes the block into Memory
        Caller::call (deadline)  --- ring --->  Answerer::next() returns it
                                                plays the block, writes it back
        ...waits, never past the deadline <---  Answerer::answered()
        reads the answer, or plays silence

    - Memory: a piece of memory both processes see (shared memory).
    - Doorbell: one process wakes the other, and the one waiting learns at
      once if the other has gone (crashed or quit).
    - Helper: the helper process, started with the memory and doorbells
      handed to it, and nothing else of Kalibre's.
    - Caller / Answerer: the numbered request and answer in the memory's
      header, so a late answer is never taken for the next block's.

    No JUCE, no allocation and no locks in Caller::call or Answerer::next and
    answered (the audio thread's side): atomics, a short spin, then the
    system's own wait with a timeout. Making Memory, Doorbells and Helpers
    allocates, and is done off the audio thread.

    Mac and Linux: shared memory from shm_open (its name removed at once, so
    nothing is left behind after a crash), doorbells are pipes, the helper is
    started with posix_spawn and finds them at fixed descriptors (3 the
    memory, 4 its bell, 5 Kalibre's). Windows: a file mapping, auto-reset
    events, CreateProcess with the handles' numbers on its command line.
*/

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace kf::apart
{
#if defined (_WIN32)
using NativeHandle = void*;           // a HANDLE
#else
using NativeHandle = int;             // a file descriptor
#endif

//==============================================================================
// A piece of memory both processes see.
class Memory
{
public:
    Memory() = default;
    ~Memory();
    Memory (Memory&&) noexcept;
    Memory& operator= (Memory&&) noexcept;
    Memory (const Memory&) = delete;
    Memory& operator= (const Memory&) = delete;

    // Made by Kalibre, `bytes` long, filled with zeros. Invalid (and `error` says why) if it couldn't be.
    static Memory create (size_t bytes, std::string& error);
    // In the helper, from what Kalibre handed it.
    static Memory adopt (NativeHandle, size_t bytes, std::string& error);

    bool valid() const { return data_ != nullptr; }
    void* data() const { return data_; }
    size_t size() const { return size_; }
    NativeHandle handle() const { return handle_; }

private:
    void release();
    void* data_ = nullptr;
    size_t size_ = 0;
#if defined (_WIN32)
    NativeHandle handle_ = nullptr;
#else
    NativeHandle handle_ = -1;
#endif
};

//==============================================================================
// One way: one process rings, the other waits for it.
class Doorbell
{
public:
    enum class Heard { Rang, TimedOut, Gone };

    Doorbell() = default;
    ~Doorbell();
    Doorbell (Doorbell&&) noexcept;
    Doorbell& operator= (Doorbell&&) noexcept;
    Doorbell (const Doorbell&) = delete;
    Doorbell& operator= (const Doorbell&) = delete;

    static Doorbell create (std::string& error);
    // In the helper: the end it was handed (it either rings or waits, not both).
    static Doorbell adoptRinging (NativeHandle);
    static Doorbell adoptWaiting (NativeHandle, NativeHandle otherProcess = {});

    bool valid() const;
    // Never blocks. Safe on the audio thread.
    void ring();
    // Waits up to `micros` (0: only looks). Gone when the process that rings it has gone.
    Heard wait (int64_t micros);
    // How late `wait` can wake after its time when nothing rings: Linux to the
    // microsecond; the Mac (a kqueue) within ~350 us; Windows within a millisecond with
    // a high-resolution timer (Windows 10 1803 on), else its tick, up to 16 ms.
    static int64_t overshootMicros();

    // After the helper is started, Kalibre lets go of the end the helper uses,
    // so the helper's going is heard (Mac and Linux; on Windows, the process).
    void keepOnlyRinging();
    void keepOnlyWaiting();
    void watchProcess (NativeHandle process);   // Windows: Gone when it ends

    NativeHandle ringEnd() const { return ringEnd_; }
    NativeHandle waitEnd() const { return waitEnd_; }

private:
    void release();
#if defined (_WIN32)
    NativeHandle ringEnd_ = nullptr, waitEnd_ = nullptr, process_ = nullptr;   // one event, both ends
    NativeHandle timer_ = nullptr;   // a high-resolution timer for waits shorter than the tick (layer 5)
#else
    NativeHandle ringEnd_ = -1, waitEnd_ = -1;
    int queue_ = -1;   // Mac: a kqueue on the waiting end, for a wait timed to the microsecond (layer 5)
#endif
};

//==============================================================================
// The helper process.
class Helper
{
public:
    Helper() = default;
    ~Helper();   // stops it if it's still running
    Helper (Helper&&) noexcept;
    Helper& operator= (Helper&&) noexcept;
    Helper (const Helper&) = delete;
    Helper& operator= (const Helper&) = delete;

    // Starts `program` with `arguments`, handing it the memory and the two
    // doorbells (it rings `toKalibre` and waits on `toHelper`). On Mac and Linux
    // they arrive as descriptors 3, 4 and 5; on Windows their numbers follow
    // `arguments` on the command line (handedOver() reads them either way).
    // Once it's started, Kalibre keeps only its own ends of the doorbells, so
    // the helper's going is heard on `toKalibre`.
    static Helper start (const std::string& program, const std::vector<std::string>& arguments,
                         const Memory&, Doorbell& toHelper, Doorbell& toKalibre, std::string& error);

    // Several lines at once (a plug-in's helper has two: the sound, and control),
    // each a memory and its two doorbells, handed over in order: on Mac and Linux
    // line i at descriptors 3 + 3i, 4 + 3i, 5 + 3i.
    struct Line { const Memory* memory; Doorbell* toHelper; Doorbell* toKalibre; };
    static Helper start (const std::string& program, const std::vector<std::string>& arguments,
                         const std::vector<Line>& lines, std::string& error);

    bool started() const;
    bool running();                 // not on the audio thread: it asks the system
    void stop();                    // asks it to end at once; waits until it has
    int exitCode();                 // once ended: its code, or minus the signal that ended it
    NativeHandle process() const;   // Windows: the process handle; elsewhere -1
    int processId() const;          // the system's number for it (its memory, in the benchmark); -1 before it starts

private:
#if defined (_WIN32)
    NativeHandle process_ = nullptr;
#else
    int pid_ = -1;
#endif
    int exit_ = 0;
    bool ended_ = false;
};

// In the helper: the memory and doorbells Kalibre handed over. Mac and Linux:
// descriptors 3, 4, 5 (`args` unused); Windows: the last four arguments
// (memory, its bell, Kalibre's bell, Kalibre's process).
struct HandedOver
{
    NativeHandle memory {}, toHelper {}, toKalibre {}, kalibre {};
};
HandedOver handedOver (const std::vector<std::string>& args, int line = 0, int lines = 1);

// This program's own path, to start it again as a helper.
std::string thisProgram();

//==============================================================================
// The numbered call and answer, at the start of the shared memory. 64 bytes,
// so the payload after it starts on a cache line of its own.
struct alignas (64) Header
{
    static constexpr uint32_t expectedMagic = 0x4b414c42;   // "KALB"
    static constexpr uint32_t currentVersion = 2;

    uint32_t magic = 0, version = 0;
    std::atomic<uint32_t> request { 0 };   // written by Kalibre: the call's number
    std::atomic<uint32_t> answer { 0 };    // written by the helper: the number it has answered
    std::atomic<uint32_t> helperReady { 0 };
    std::atomic<uint32_t> stop { 0 };      // Kalibre asks the helper to end
    // Each side says when it's asleep, waiting for the other: only then is it rung.
    // A ring costs the ringer ~11 us on the Mac (the system wakes the sleeper), and
    // 64 plug-ins apart at 64-sample blocks rang 64 times a block (layer 5).
    std::atomic<uint32_t> helperAsleep { 0 };
    std::atomic<uint32_t> kalibreAsleep { 0 };
};
static_assert (std::atomic<uint32_t>::is_always_lock_free, "the header's numbers must work across processes");
static_assert (sizeof (Header) == 64);

inline Header& headerOf (const Memory& m) { return *static_cast<Header*> (m.data()); }
inline void* payloadOf (const Memory& m) { return static_cast<char*> (m.data()) + sizeof (Header); }
inline size_t payloadSize (const Memory& m) { return m.size() > sizeof (Header) ? m.size() - sizeof (Header) : 0; }

// What a thread waiting for a helper's answer can do meanwhile (layer 5): most of a
// call is waiting (the helper waking, its answer coming back), so whoever plays the
// calls (Kalibre's graph) sets this for its threads, and a waiting call runs it while
// it returns true: something else ready, perhaps another helper's call, which then
// plays at the same time. Plain function and context: nothing to allocate on the
// audio thread. A call made inside it may run it again, up to `mostNested` deep.
struct WhileWaiting
{
    bool (*run) (void*) = nullptr;
    void* context = nullptr;
};
inline thread_local WhileWaiting whileWaiting;
inline thread_local int64_t lentMicros = 0;   // time this thread spent on it inside calls, for CPU meters
inline constexpr int mostNested = 16;

// Kalibre's side.
class Caller
{
public:
    Caller (Memory&, Doorbell& toHelper, Doorbell& toKalibre);

    enum class Result { Answered, Late, Gone };
    // Rings, then waits for this call's answer until `deadlineMicros` from now:
    // spins for the first `spinMicros` (the answer is often that quick), then
    // waits on the doorbell (running `whileWaiting` first, while it has something). Late: no answer in time (the block is silence;
    // the answer, when it comes, is ignored). Gone: the helper has ended.
    // Safe on the audio thread.
    Result call (int64_t deadlineMicros, int64_t spinMicros = 20);
    uint32_t lastCall() const { return number; }

    // Whether the last call has been answered. A line whose request and answer share memory
    // (the control line) mustn't be written again until it has: the late answer would land
    // over the next request. `catchUp` waits for it, up to `deadlineMicros`, as `call` does.
    bool answered() const { return header.answer.load (std::memory_order_acquire) == number; }
    Result catchUp (int64_t deadlineMicros);

    // Not on the audio thread: waits until the helper says it's ready, or has gone.
    Result waitForHelper (int64_t timeoutMicros);
    // Asks the helper to end (it finishes the call it's in).
    void askToStop();

private:
    Result await (int64_t deadlineMicros, int64_t spinMicros);
    Header& header;
    Doorbell& toHelper;
    Doorbell& toKalibre;
    uint32_t number = 0;
};

// The helper's side.
class Answerer
{
public:
    Answerer (Memory&, Doorbell& toHelper, Doorbell& toKalibre);

    enum class Next { Call, Stop, Gone };
    // Waits for Kalibre's next call; Stop when asked to end, Gone when Kalibre has.
    Next next();
    uint32_t current() const { return number; }
    // The call's answer is in the memory.
    void answered();
    // Once, when the helper is ready for calls.
    void ready();
    // Whether Kalibre's side of the memory is the same channel as this one (its magic and
    // version): a helper from another build of Kalibre won't answer.
    bool agrees() const { return header.magic == Header::expectedMagic && header.version == Header::currentVersion; }

private:
    Header& header;
    Doorbell& toHelper;
    Doorbell& toKalibre;
    uint32_t number = 0;
};

// The time now in microseconds, from a clock that never goes back.
int64_t nowMicros();

// Makes the calling thread a real-time one, as the audio thread is, for
// blocks of `periodMicros`: the helper's thread that plays the plug-in calls
// it, so the system wakes it at once when Kalibre rings. False if the system
// refused (Linux without the right to; the thread carries on as it was).
// Mac: a time-constraint policy; Linux: SCHED_FIFO; Windows: time-critical priority.
bool makeRealtime (int64_t periodMicros);
} // namespace kf::apart
