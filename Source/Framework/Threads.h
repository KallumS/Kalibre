/*
    kf::Thread and kf::WaitableEvent - Kalibre's own threads (decision 0194, layer 4 of stage 3).
    docs/framework/threads.md explains them in full.

    A thread with a name and a priority, run() overridden, stopped by asking
    (signalThreadShouldExit, threadShouldExit) and waiting, as JUCE's Thread is,
    with the same calls under the same names and the same answers: startThread
    is false if it's already running; isThreadRunning is true from startThread
    until run() returns; stopThread waits as long as it's told and, if the
    thread still hasn't finished, stops it by force, as JUCE's does (and says so
    on stderr). Its own event (wait, notify) and WaitableEvent are JUCE's: an
    event let through once (or until reset, made with manualReset), a wait of
    a negative time is a wait for ever.

    Priorities as JUCE gives them, each system's own way: on the Mac, the
    thread's quality of service (highest: user-interactive, high:
    user-initiated, normal: default, low: utility, background); on Windows,
    the thread's priority (time-critical, highest, normal, lowest, idle); on
    Linux, nothing, as JUCE's (its threads are all the system's default).
    Real-time threads (startRealtimeThread, 0199 layer 6; written again for
    Kalibre, 0201): on the Mac a time-constraint policy (each run 10 ms unless
    told); on Linux the round-robin scheduler at the priority asked for
    (refused without the right to it); on Windows time-critical, and the whole
    program raised to real-time priority.

    Names as each system shows them (in a debugger, a crash report, Activity
    Monitor), and two better than JUCE's: on Linux a name is cut to the 15
    bytes the system takes (JUCE's longer names were refused, so not shown);
    on Windows it's given with SetThreadDescription (JUCE's only in a debug
    build).

    No JUCE. Proved against JUCE's Thread in an app test (Tests/App/TestOwnThreads.cpp)
    and on its own (Tests/Framework/TestThreads.cpp).
*/

#pragma once

#include "Text.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace kf
{

//==============================================================================
class WaitableEvent
{
public:
    explicit WaitableEvent (bool manualReset = false) noexcept;

    // Waits until signalled, or the time has passed (a negative time: for ever).
    // True if it was signalled; then, unless made with manualReset, it's reset.
    bool wait (double timeOutMilliseconds = -1.0) const;
    void signal() const;
    void reset() const;

private:
    const bool useManualReset;
    mutable std::mutex mutex;
    mutable std::condition_variable condition;
    mutable bool triggered = false;

    WaitableEvent (const WaitableEvent&) = delete;
    WaitableEvent& operator= (const WaitableEvent&) = delete;
};

//==============================================================================
class Thread
{
public:
    enum class Priority { highest = 2, high = 1, normal = 0, low = -1, background = -2 };
    using ThreadID = void*;

    // What a real-time thread asks for: a priority 0 to 10 (Linux's scheduler), and
    // times in milliseconds (the Mac's: how often it runs, how long each run takes).
    struct RealtimeOptions
    {
        RealtimeOptions withPriority (int p) const               { auto o = *this; o.priority = p < 0 ? 0 : (p > 10 ? 10 : p); return o; }
        RealtimeOptions withProcessingTimeMs (double ms) const    { auto o = *this; o.processingTimeMs = ms; return o; }
        RealtimeOptions withMaximumProcessingTimeMs (double ms) const { auto o = *this; o.maximumProcessingTimeMs = ms; return o; }
        RealtimeOptions withApproximateAudioProcessingTime (int samplesPerFrame, double sampleRate) const
            { return withMaximumProcessingTimeMs ((samplesPerFrame / sampleRate) * 1000.0); }
        RealtimeOptions withPeriodMs (double ms) const            { auto o = *this; o.periodMs = ms; return o; }
        RealtimeOptions withPeriodHz (double hz) const            { return withPeriodMs (1'000.0 / hz); }
        int getPriority() const                                   { return priority; }
        std::optional<double> getProcessingTimeMs() const         { return processingTimeMs; }
        std::optional<double> getMaximumProcessingTimeMs() const  { return maximumProcessingTimeMs; }
        std::optional<double> getPeriodMs() const                 { return periodMs; }

    private:
        int priority = 5;
        std::optional<double> processingTimeMs, maximumProcessingTimeMs, periodMs;
    };

    explicit Thread (const String& threadName, size_t threadStackSize = 0);
    // Stops the thread if it's still running, waiting as long as it takes. Stop it
    // in the derived class's destructor: by here, its members are gone.
    virtual ~Thread();

    virtual void run() = 0;

    bool startThread();
    bool startThread (Priority);
    // False if it's running, or the system wouldn't make it real-time (then it isn't started).
    bool startRealtimeThread (const RealtimeOptions&);
    bool isRealtime() const noexcept { return realtime.has_value(); }
    // Asks it to stop, wakes it, waits (a negative time: for ever). False if it
    // had to be stopped by force.
    bool stopThread (int timeOutMilliseconds);
    bool isThreadRunning() const;

    void signalThreadShouldExit();
    bool threadShouldExit() const;
    static bool currentThreadShouldExit();
    bool waitForThreadToExit (int timeOutMilliseconds) const;

    // The thread's own event: wait in run(), notify from anywhere.
    bool wait (double timeOutMilliseconds) const;
    void notify() const;

    const String& getThreadName() const noexcept { return threadName; }
    ThreadID getThreadId() const noexcept { return threadId.load(); }

    static Thread* getCurrentThread();
    static ThreadID getCurrentThreadId();
    static void setCurrentThreadName (const String&);
    static void sleep (int milliseconds);
    static void yield();

    // A thread that runs the function once and deletes itself.
    static bool launch (std::function<void()>);
    static bool launch (Priority, std::function<void()>);

    // Called on the thread asking it to stop, as signalThreadShouldExit is.
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void exitSignalSent() = 0;
    };
    void addListener (Listener*);
    void removeListener (Listener*);

private:
    struct State;
    const String threadName;
    const size_t threadStackSize;
    std::shared_ptr<State> state;
    std::atomic<ThreadID> threadId { nullptr };
    std::atomic<bool> shouldExit { false };
    bool deleteOnThreadEnd = false;
    std::optional<RealtimeOptions> realtime;
    bool startThreadInternal (Priority);
    WaitableEvent defaultEvent;
    std::recursive_mutex startStopLock;
    std::mutex listenerLock;
    std::vector<Listener*> listeners;

    mutable std::mutex stateLock;
    void threadEntryPoint();
    void killThread();
    static void runOnNewThread (void*);
    std::shared_ptr<State> getState() const;
    void setState (std::shared_ptr<State>);

    Thread (const Thread&) = delete;
    Thread& operator= (const Thread&) = delete;
};

//==============================================================================
// A few threads that run jobs in the order given, as JUCE's ThreadPool does for
// the calls Kalibre makes: addJob, and removeAllJobs, which drops the jobs not
// begun and waits for those running (asked to stop, if told to interrupt them;
// a job asks with ThreadPool::currentJobShouldExit()). One difference: going,
// it waits for a running job however long it takes, where JUCE's gives up after
// five seconds and then stops its threads by force.
class ThreadPool
{
public:
    explicit ThreadPool (int numberOfThreads, const String& threadName = "Pool",
                         Thread::Priority = Thread::Priority::normal);
    ~ThreadPool();

    void addJob (std::function<void()>);
    // True once no job is running (a negative time: waits for ever).
    bool removeAllJobs (bool interruptRunningJobs, int timeOutMilliseconds);
    int getNumJobs() const;     // waiting and running
    int getNumThreads() const noexcept { return (int) workers.size(); }
    static bool currentJobShouldExit();

private:
    class Worker;
    struct Running { std::atomic<bool> shouldExit { false }; };
    mutable std::mutex lock;
    std::condition_variable changed;
    std::vector<std::function<void()>> waiting;   // first in, first out
    std::vector<std::shared_ptr<Running>> running;
    bool closing = false;
    std::vector<std::unique_ptr<Worker>> workers;

    std::function<void()> next (std::shared_ptr<Running>&);
    void finished (const std::shared_ptr<Running>&);

    ThreadPool (const ThreadPool&) = delete;
    ThreadPool& operator= (const ThreadPool&) = delete;
};

} // namespace kf
