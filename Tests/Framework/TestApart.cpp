// kf::apart (decision 0192): Kalibre and a helper process, a call and an answer
// per block. The test program starts itself again as the helper
// (`--kalibre-apart-test <mode> <bytes> [n]`), which answers, crashes, hangs
// or answers late, as each test needs.
#include "Check.h"
#include "Apart.h"

#if defined (_WIN32)
 #include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <new>
#include <thread>
#include <vector>

using namespace kf::apart;

namespace
{
// The payload: the call's number, how many samples, the samples.
struct Block
{
    uint32_t call = 0;
    uint32_t count = 0;
    float samples[256];
};

constexpr size_t memoryBytes = sizeof (Header) + sizeof (Block);

struct Rig
{
    Memory memory;
    Doorbell toHelper, toKalibre;
    Helper helper;
    std::string error;

    explicit Rig (const std::string& mode, int n = 0)
    {
        memory = Memory::create (memoryBytes, error);
        toHelper = Doorbell::create (error);
        toKalibre = Doorbell::create (error);
        CHECK (memory.valid());
        CHECK (toHelper.valid());
        CHECK (toKalibre.valid());
        new (memory.data()) Header();
        helper = Helper::start (thisProgram(), { "--kalibre-apart-test", mode, std::to_string (memoryBytes), std::to_string (n) },
                                memory, toHelper, toKalibre, error);
        if (! error.empty()) std::printf ("  %s\n", error.c_str());
        CHECK (helper.started());
    }
    Block& block() { return *static_cast<Block*> (payloadOf (memory)); }
};

double percentile (std::vector<double> v, double p)
{
    if (v.empty()) return 0;
    std::sort (v.begin(), v.end());
    return v[std::min (v.size() - 1, (size_t) ((double) v.size() * p))];
}
} // namespace

// The helper's side: run by TestMain when the first argument is --kalibre-apart-test.
int apartTestHelper (int argc, char** argv)
{
    std::vector<std::string> args (argv + 1, argv + argc);
    const std::string mode = args.size() > 1 ? args[1] : "echo";
    const size_t bytes = args.size() > 2 ? (size_t) std::stoull (args[2]) : memoryBytes;
    const int n = args.size() > 3 ? std::atoi (args[3].c_str()) : 0;
    const auto handed = handedOver (args);
    std::string error;
    Memory memory = Memory::adopt (handed.memory, bytes, error);
    if (! memory.valid()) { std::fprintf (stderr, "helper: %s\n", error.c_str()); return 2; }
    Doorbell toHelper = Doorbell::adoptWaiting (handed.toHelper, handed.kalibre);
    Doorbell toKalibre = Doorbell::adoptRinging (handed.toKalibre);
    Answerer answerer (memory, toHelper, toKalibre);
    auto& b = *static_cast<Block*> (payloadOf (memory));
    if (mode == "echo-realtime") makeRealtime (1333);
    answerer.ready();
    int answered = 0;
    for (;;)
    {
        switch (answerer.next())
        {
            case Answerer::Next::Stop: return 0;
            case Answerer::Next::Gone: return 7;   // Kalibre has gone: the helper goes too
            case Answerer::Next::Call: break;
        }
        if (mode == "crash" && answered == n)
        {
           #if defined (_WIN32)
            std::_Exit (3);   // no error box on a CI machine with nobody to click it
           #else
            std::abort();
           #endif
        }
        if (mode == "hang" && answered == n)
            for (;;) std::this_thread::sleep_for (std::chrono::seconds (1));
        if (mode == "slow") std::this_thread::sleep_for (std::chrono::milliseconds (n));
        for (uint32_t i = 0; i < b.count && i < 256; ++i) b.samples[i] = -b.samples[i];
        b.call = answerer.current();
        answerer.answered();
        ++answered;
    }
}

TEST ("apart: a helper answers 10,000 calls, each with its own block, in time")
{
    Rig rig ("echo");
    CHECK (Caller (rig.memory, rig.toHelper, rig.toKalibre).waitForHelper (10'000'000) == Caller::Result::Answered);
    Caller caller (rig.memory, rig.toHelper, rig.toKalibre);
    std::vector<double> micros;
    int wrong = 0, notAnswered = 0;
    for (int call = 0; call < 10000; ++call)
    {
        auto& b = rig.block();
        b.count = 64;
        for (int i = 0; i < 64; ++i) b.samples[i] = (float) (call * 64 + i);
        const auto t = nowMicros();
        // A generous deadline: CI's machines are shared. What it took is what's measured.
        if (caller.call (100'000) != Caller::Result::Answered) { ++notAnswered; continue; }
        micros.push_back ((double) (nowMicros() - t));
        if (b.call != caller.lastCall()) ++wrong;
        for (int i = 0; i < 64; ++i) if (b.samples[i] != -(float) (call * 64 + i)) { ++wrong; break; }
    }
    CHECK_EQ (notAnswered, 0);
    CHECK_EQ (wrong, 0);
    std::printf ("  back to back (the helper still awake): %.1f us (half of them faster), %.1f us (99 in 100 faster)\n",
                 percentile (micros, 0.5), percentile (micros, 0.99));
    // As when playing: a call every block (64 samples at 48 kHz), the helper asleep in between.
    micros.clear();
    for (int call = 0; call < 1500; ++call)
    {
        std::this_thread::sleep_for (std::chrono::microseconds (1333));
        rig.block().count = 64;
        const auto t = nowMicros();
        if (caller.call (100'000) != Caller::Result::Answered) { ++notAnswered; continue; }
        micros.push_back ((double) (nowMicros() - t));
    }
    CHECK_EQ (notAnswered, 0);
    std::printf ("  a call every 1.33 ms, both threads ordinary: %.1f us (half), %.1f us (99 in 100), %.1f us (slowest)\n",
                 percentile (micros, 0.5), percentile (micros, 0.99), percentile (micros, 1.0));
    caller.askToStop();
}

TEST ("apart: with both threads real-time, as when playing, a block's round trip is a small part of it")
{
    Rig rig ("echo-realtime");
    Caller caller (rig.memory, rig.toHelper, rig.toKalibre);
    CHECK (caller.waitForHelper (10'000'000) == Caller::Result::Answered);
    // This thread stands in for the audio thread: real-time too (refused on Linux without the right; measured anyway).
    std::vector<double> micros;
    int notAnswered = 0;
    std::thread audio ([&]
    {
        const bool realtime = makeRealtime (1333);
        std::printf ("  this thread real-time: %s\n", realtime ? "yes" : "no (refused)");
        for (int call = 0; call < 3000; ++call)
        {
            std::this_thread::sleep_for (std::chrono::microseconds (1333));
            rig.block().count = 64;
            const auto t = nowMicros();
            if (caller.call (100'000) != Caller::Result::Answered) { ++notAnswered; continue; }
            micros.push_back ((double) (nowMicros() - t));
        }
    });
    audio.join();
    CHECK_EQ (notAnswered, 0);
    std::printf ("  a call every 1.33 ms, both real-time: %.1f us (half), %.1f us (99 in 100), %.1f us (slowest)\n",
                 percentile (micros, 0.5), percentile (micros, 0.99), percentile (micros, 1.0));
    caller.askToStop();
    for (int i = 0; i < 200 && rig.helper.running(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
    CHECK (! rig.helper.running());
    CHECK_EQ (rig.helper.exitCode(), 0);
}

TEST ("apart: a helper that crashes is heard at once, not at the deadline, and Kalibre goes on")
{
    Rig rig ("crash", 5);
    Caller caller (rig.memory, rig.toHelper, rig.toKalibre);
    CHECK (caller.waitForHelper (10'000'000) == Caller::Result::Answered);
    for (int i = 0; i < 5; ++i)
    {
        rig.block().count = 0;
        CHECK (caller.call (2'000'000) == Caller::Result::Answered);
    }
    const auto t = nowMicros();
    const auto r = caller.call (5'000'000);   // the sixth: the helper crashes on it
    const auto took = nowMicros() - t;
    CHECK (r == Caller::Result::Gone);
    CHECK (took < 2'000'000);   // heard when it went, long before the 5 s deadline
    std::printf ("  the crash heard after %.1f ms\n", (double) took / 1000.0);
    // And after: every call is Gone at once, never a wait.
    const auto t2 = nowMicros();
    CHECK (caller.call (5'000'000) == Caller::Result::Gone);
    CHECK (nowMicros() - t2 < 100'000);
    // A crashed process's connections close a moment before the system counts it as
    // ended (Linux: its files are closed before it's a zombie), so that's waited for.
    for (int i = 0; i < 200 && rig.helper.running(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
    CHECK (! rig.helper.running());
    CHECK (rig.helper.exitCode() != 0);
}

TEST ("apart: a helper that hangs holds each call no longer than its deadline")
{
    Rig rig ("hang", 3);
    Caller caller (rig.memory, rig.toHelper, rig.toKalibre);
    CHECK (caller.waitForHelper (10'000'000) == Caller::Result::Answered);
    for (int i = 0; i < 3; ++i) CHECK (caller.call (2'000'000) == Caller::Result::Answered);
    std::vector<double> late;
    int notLate = 0;
    // Called from a thread standing in for the audio thread, which makes these
    // calls in Kalibre: real-time, as it is (refused on Linux without the right).
    // On an ordinary thread a busy CI Mac woke the caller 3 ms late (6 ms median).
    std::thread audio ([&]
    {
        makeRealtime (1333);
        for (int i = 0; i < 20; ++i)
        {
            const auto t = nowMicros();
            if (caller.call (3000) != Caller::Result::Late) ++notLate;   // a 3 ms deadline, as a block's would be
            late.push_back ((double) (nowMicros() - t));
        }
    });
    audio.join();
    CHECK_EQ (notLate, 0);
    // Over by no more than a shared machine's scheduling (the deadline itself is 3 ms).
    CHECK (percentile (late, 0.5) < 3000 + 2000);
    std::printf ("  a call to a hung helper returned after %.2f ms (median), %.2f ms (slowest)\n",
                 percentile (late, 0.5) / 1000.0, percentile (late, 1.0) / 1000.0);
    CHECK (rig.helper.running());
    rig.helper.stop();
    CHECK (! rig.helper.running());
}

TEST ("apart: a late answer is never taken for a later call's")
{
    Rig rig ("slow", 30);   // each answer 30 ms after its call
    Caller caller (rig.memory, rig.toHelper, rig.toKalibre);
    CHECK (caller.waitForHelper (10'000'000) == Caller::Result::Answered);
    rig.block().count = 0;
    CHECK (caller.call (5000) == Caller::Result::Late);   // answered 25 ms after it was given up on
    std::this_thread::sleep_for (std::chrono::milliseconds (10));
    CHECK (caller.call (2'000'000) == Caller::Result::Answered);
    CHECK_EQ (rig.block().call, caller.lastCall());
    caller.askToStop();
}

// The processor time this thread has used, in microseconds.
int64_t threadCpuMicros()
{
   #if defined (_WIN32)
    FILETIME created, ended, kernel, user;
    GetThreadTimes (GetCurrentThread(), &created, &ended, &kernel, &user);
    auto micros = [] (FILETIME f) { return (int64_t) ((((uint64_t) f.dwHighDateTime << 32) | f.dwLowDateTime) / 10); };
    return micros (kernel) + micros (user);
   #else
    timespec t {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
    return (int64_t) t.tv_sec * 1'000'000 + t.tv_nsec / 1000;
   #endif
}

// Layer 5: a waiting call sleeps until the answer. The Mac's wait counted whole
// milliseconds, and Windows' its timer's tick (up to 16 ms), so the last of each call
// was spent looking again and yielding: a core kept busy that the helpers needed.
TEST ("apart: a call waiting for its answer sleeps: little of its thread's processor time")
{
    Rig rig ("slow", 2);   // each answer 2 ms after its call
    Caller caller (rig.memory, rig.toHelper, rig.toKalibre);
    CHECK (caller.waitForHelper (10'000'000) == Caller::Result::Answered);
    rig.block().count = 0;
    const auto wall0 = nowMicros();
    const auto cpu0 = threadCpuMicros();
    int answered = 0;
    // Each call may wait 100 ms: a busy CI machine wakes the helper late (Build 534's Mac
    // answered fewer than 90 in 2.7 ms, Build 915's 86 in 20 ms, 19 ms a call). Waiting longer
    // only makes a spinning wait show more.
    for (int i = 0; i < 100; ++i) answered += caller.call (100'000) == Caller::Result::Answered ? 1 : 0;
    const auto wall = nowMicros() - wall0, cpu = threadCpuMicros() - cpu0;
    std::printf ("  100 calls answered after 2 ms: %d answered, %.0f ms taken, %.1f ms of this thread's processor time\n", answered, wall / 1000.0, cpu / 1000.0);
    CHECK (answered > 90);
    CHECK (cpu < wall / 5);
    caller.askToStop();
}

#if ! defined (_WIN32)
TEST ("apart: when Kalibre's end goes, the helper ends by itself")
{
    Rig rig ("echo");
    Caller caller (rig.memory, rig.toHelper, rig.toKalibre);
    CHECK (caller.waitForHelper (10'000'000) == Caller::Result::Answered);
    rig.toHelper = Doorbell();   // as if Kalibre had quit or crashed
    for (int i = 0; i < 300 && rig.helper.running(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
    CHECK (! rig.helper.running());
    CHECK_EQ (rig.helper.exitCode(), 7);
}
#endif
