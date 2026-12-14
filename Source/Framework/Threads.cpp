// kf::Thread and kf::WaitableEvent (decision 0194, layer 4): JUCE's Thread's ways,
// each system's own calls. docs/framework/threads.md.
#include "Threads.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <process.h>
#else
 #include <pthread.h>
 #include <sched.h>
 #if defined (__linux__)
  #include <cxxabi.h>
 #endif
 #if defined (__APPLE__)
  #include <pthread/qos.h>
 #endif
#endif

namespace kf
{

//==============================================================================
WaitableEvent::WaitableEvent (bool manualReset) noexcept : useManualReset (manualReset) {}

bool WaitableEvent::wait (double timeOutMilliseconds) const
{
    std::unique_lock<std::mutex> lock (mutex);
    if (! triggered)
    {
        if (timeOutMilliseconds < 0)
            condition.wait (lock, [this] { return triggered; });
        else if (! condition.wait_for (lock, std::chrono::duration<double, std::milli> (timeOutMilliseconds), [this] { return triggered; }))
            return false;
    }
    if (! useManualReset) triggered = false;
    return true;
}

void WaitableEvent::signal() const
{
    std::lock_guard<std::mutex> lock (mutex);
    triggered = true;
    condition.notify_all();
}

void WaitableEvent::reset() const
{
    std::lock_guard<std::mutex> lock (mutex);
    triggered = false;
}

//==============================================================================
// What outlives the Thread object while its thread runs: whether it's running,
// and the system's handle to it (to stop it by force).
struct Thread::State
{
    std::mutex mutex;
    std::condition_variable finished;
    bool running = false;
    WaitableEvent go;
   #if defined (_WIN32)
    HANDLE handle = nullptr;
    ~State() { if (handle != nullptr) CloseHandle (handle); }
   #else
    pthread_t handle {};
   #endif
};

namespace
{
thread_local Thread* currentThread = nullptr;

struct Start
{
    Thread* thread;
    std::shared_ptr<void> state;
};

// A name cut to what the system takes, at a character's edge.
std::string cutName (const std::string& name, size_t most)
{
    if (name.size() <= most) return name;
    size_t end = most;
    while (end > 0 && (static_cast<unsigned char> (name[end]) & 0xc0) == 0x80) --end;
    return name.substr (0, end);
}

#if defined (__APPLE__)
qos_class_t qosFor (Thread::Priority p)
{
    switch (p)
    {
        case Thread::Priority::highest:    return QOS_CLASS_USER_INTERACTIVE;
        case Thread::Priority::high:       return QOS_CLASS_USER_INITIATED;
        case Thread::Priority::low:        return QOS_CLASS_UTILITY;
        case Thread::Priority::background: return QOS_CLASS_BACKGROUND;
        case Thread::Priority::normal:     break;
    }
    return QOS_CLASS_DEFAULT;
}
#elif defined (_WIN32)
int windowsPriorityFor (Thread::Priority p)
{
    switch (p)
    {
        case Thread::Priority::highest:    return THREAD_PRIORITY_TIME_CRITICAL;
        case Thread::Priority::high:       return THREAD_PRIORITY_HIGHEST;
        case Thread::Priority::low:        return THREAD_PRIORITY_LOWEST;
        case Thread::Priority::background: return THREAD_PRIORITY_IDLE;
        case Thread::Priority::normal:     break;
    }
    return THREAD_PRIORITY_NORMAL;
}
#endif
} // namespace

Thread::Thread (const String& name, size_t stackSize)
    : threadName (name), threadStackSize (stackSize), state (std::make_shared<State>())
{
}

Thread::~Thread()
{
    if (deleteOnThreadEnd) return;
    stopThread (-1);
}

bool Thread::startThread() { return startThread (Priority::normal); }

bool Thread::startThread (Priority priority)
{
    std::lock_guard<std::recursive_mutex> sl (startStopLock);
    if (isThreadRunning()) return false;
    shouldExit = false;

    // A new state each time: one stopped by force may never say it's done.
    auto s = std::make_shared<State>();
    { std::lock_guard<std::mutex> l (s->mutex); s->running = true; }
    auto* start = new Start { this, s };

   #if defined (_WIN32)
    unsigned id = 0;
    auto handle = (HANDLE) _beginthreadex (nullptr, (unsigned) threadStackSize,
                                           [] (void* d) -> unsigned { runOnNewThread (d); return 0; },
                                           start, CREATE_SUSPENDED, &id);
    if (handle == nullptr) { delete start; return false; }
    SetThreadPriority (handle, windowsPriorityFor (priority));
    s->handle = handle;
    threadId = (ThreadID) (uintptr_t) id;
    setState (s);
    ResumeThread (handle);
   #else
    pthread_attr_t attr;
    pthread_attr_init (&attr);
    if (threadStackSize != 0) pthread_attr_setstacksize (&attr, threadStackSize);
   #if defined (__APPLE__)
    pthread_attr_set_qos_class_np (&attr, qosFor (priority), 0);
   #else
    (void) priority;   // as JUCE's on Linux: every thread the system's default
   #endif
    pthread_t handle {};
    const int made = pthread_create (&handle, &attr, [] (void* d) -> void* { runOnNewThread (d); return nullptr; }, start);
    pthread_attr_destroy (&attr);
    if (made != 0) { delete start; return false; }
    pthread_detach (handle);
    s->handle = handle;
    threadId = (ThreadID) handle;
    setState (s);
   #endif
    s->go.signal();
    return true;
}

void Thread::runOnNewThread (void* data)
{
    auto* st = static_cast<Start*> (data);
    auto* t = st->thread;
    auto keep = std::static_pointer_cast<State> (st->state);
    delete st;
    keep->go.wait();
    t->threadEntryPoint();   // may delete t: nothing of it is touched after
    {
        std::lock_guard<std::mutex> l (keep->mutex);
        keep->running = false;
    }
    keep->finished.notify_all();
}

std::shared_ptr<Thread::State> Thread::getState() const
{
    std::lock_guard<std::mutex> l (stateLock);
    return state;
}

void Thread::setState (std::shared_ptr<State> s)
{
    std::lock_guard<std::mutex> l (stateLock);
    state = std::move (s);
}

void Thread::threadEntryPoint()
{
    currentThread = this;
    if (threadName.isNotEmpty()) setCurrentThreadName (threadName);
    try { run(); }
   #if defined (__linux__)
    catch (abi::__forced_unwind&) { throw; }   // stopped by force: glibc's unwinding must go on
   #endif
    catch (...) {}   // as JUCE's: run() mustn't throw, and a throw ends the thread
    currentThread = nullptr;
    threadId = nullptr;
    if (deleteOnThreadEnd) delete this;
}

bool Thread::isThreadRunning() const
{
    auto s = getState();
    std::lock_guard<std::mutex> l (s->mutex);
    return s->running;
}

void Thread::signalThreadShouldExit()
{
    shouldExit = true;
    std::vector<Listener*> copy;
    {
        std::lock_guard<std::mutex> l (listenerLock);
        copy = listeners;
    }
    for (auto* l : copy) l->exitSignalSent();
}

bool Thread::threadShouldExit() const { return shouldExit; }

bool Thread::currentThreadShouldExit()
{
    if (auto* t = getCurrentThread()) return t->threadShouldExit();
    return false;
}

bool Thread::waitForThreadToExit (int timeOutMilliseconds) const
{
    auto s = getState();
    std::unique_lock<std::mutex> l (s->mutex);
    if (timeOutMilliseconds < 0)
    {
        s->finished.wait (l, [&] { return ! s->running; });
        return true;
    }
    return s->finished.wait_for (l, std::chrono::milliseconds (timeOutMilliseconds), [&] { return ! s->running; });
}

bool Thread::stopThread (int timeOutMilliseconds)
{
    std::lock_guard<std::recursive_mutex> sl (startStopLock);
    if (! isThreadRunning()) return true;
    signalThreadShouldExit();
    notify();
    if (waitForThreadToExit (timeOutMilliseconds)) return true;

    std::fprintf (stderr, "kf: the thread \"%s\" didn't stop within %d ms, so it's stopped by force\n",
                  threadName.toRawUTF8(), timeOutMilliseconds);
    killThread();
    return false;
}

void Thread::killThread()
{
    auto s = getState();
   #if defined (_WIN32)
    if (s->handle != nullptr) TerminateThread (s->handle, 0);
   #else
    pthread_cancel (s->handle);
   #endif
    {
        std::lock_guard<std::mutex> l (s->mutex);
        s->running = false;
    }
    s->finished.notify_all();
    threadId = nullptr;
}

bool Thread::wait (double timeOutMilliseconds) const { return defaultEvent.wait (timeOutMilliseconds); }
void Thread::notify() const { defaultEvent.signal(); }

Thread* Thread::getCurrentThread() { return currentThread; }

Thread::ThreadID Thread::getCurrentThreadId()
{
   #if defined (_WIN32)
    return (ThreadID) (uintptr_t) GetCurrentThreadId();
   #else
    return (ThreadID) pthread_self();
   #endif
}

void Thread::setCurrentThreadName (const String& name)
{
   #if defined (__APPLE__)
    pthread_setname_np (cutName (name.toStdString(), 63).c_str());
   #elif defined (_WIN32)
    using SetDescription = HRESULT (WINAPI*) (HANDLE, PCWSTR);
    static const auto setDescription = (SetDescription) (void*) GetProcAddress (GetModuleHandleW (L"kernel32.dll"), "SetThreadDescription");
    if (setDescription != nullptr)
    {
        const auto& utf8 = name.toStdString();
        const int n = MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), nullptr, 0);
        std::wstring w ((size_t) n, L'\0');
        MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), w.data(), n);
        setDescription (GetCurrentThread(), w.c_str());
    }
   #else
    pthread_setname_np (pthread_self(), cutName (name.toStdString(), 15).c_str());
   #endif
}

void Thread::sleep (int milliseconds)
{
   #if defined (_WIN32)
    // As JUCE's: a short wait on an event that never comes back on time, where
    // Sleep could return late.
    static HANDLE never = CreateEventW (nullptr, FALSE, FALSE, nullptr);
    if (milliseconds >= 10 || never == nullptr) Sleep ((DWORD) std::max (0, milliseconds));
    else WaitForSingleObject (never, (DWORD) std::max (0, milliseconds));
   #else
    std::this_thread::sleep_for (std::chrono::milliseconds (milliseconds));
   #endif
}

void Thread::yield()
{
   #if defined (_WIN32)
    SwitchToThread();
   #else
    sched_yield();
   #endif
}

namespace
{
struct LambdaThread final : public Thread
{
    explicit LambdaThread (std::function<void()> f) : Thread ("Kalibre: anonymous"), fn (std::move (f)) {}
    void run() override { fn(); fn = nullptr; }
    std::function<void()> fn;
};
} // namespace

bool Thread::launch (std::function<void()> f) { return launch (Priority::normal, std::move (f)); }

bool Thread::launch (Priority priority, std::function<void()> f)
{
    auto t = std::make_unique<LambdaThread> (std::move (f));
    static_cast<Thread*> (t.get())->deleteOnThreadEnd = true;
    if (! t->startThread (priority)) return false;
    t.release();
    return true;
}

void Thread::addListener (Listener* l)
{
    std::lock_guard<std::mutex> lock (listenerLock);
    if (std::find (listeners.begin(), listeners.end(), l) == listeners.end()) listeners.push_back (l);
}

void Thread::removeListener (Listener* l)
{
    std::lock_guard<std::mutex> lock (listenerLock);
    listeners.erase (std::remove (listeners.begin(), listeners.end(), l), listeners.end());
}

//==============================================================================
namespace { thread_local std::atomic<bool>* currentJobExit = nullptr; }

class ThreadPool::Worker final : public Thread
{
public:
    Worker (ThreadPool& p, const String& name) : Thread (name), pool (p) {}
    ~Worker() override { stopThread (-1); }

    void run() override
    {
        for (;;)
        {
            std::shared_ptr<Running> job;
            auto f = pool.next (job);
            if (! f) return;
            currentJobExit = &job->shouldExit;
            f();
            currentJobExit = nullptr;
            pool.finished (job);
        }
    }

private:
    ThreadPool& pool;
};

ThreadPool::ThreadPool (int numberOfThreads, const String& threadName, Thread::Priority priority)
{
    for (int i = 0; i < std::max (1, numberOfThreads); ++i)
    {
        workers.push_back (std::make_unique<Worker> (*this, threadName));
        workers.back()->startThread (priority);
    }
}

ThreadPool::~ThreadPool()
{
    removeAllJobs (true, -1);
    {
        const std::lock_guard<std::mutex> l (lock);
        closing = true;
    }
    changed.notify_all();
    workers.clear();   // each waits for its thread to finish
}

void ThreadPool::addJob (std::function<void()> job)
{
    if (! job) return;
    {
        const std::lock_guard<std::mutex> l (lock);
        waiting.push_back (std::move (job));
    }
    changed.notify_all();
}

std::function<void()> ThreadPool::next (std::shared_ptr<Running>& job)
{
    std::unique_lock<std::mutex> l (lock);
    changed.wait (l, [this] { return closing || ! waiting.empty(); });
    if (waiting.empty()) return {};
    auto f = std::move (waiting.front());
    waiting.erase (waiting.begin());
    job = std::make_shared<Running>();
    running.push_back (job);
    return f;
}

void ThreadPool::finished (const std::shared_ptr<Running>& job)
{
    {
        const std::lock_guard<std::mutex> l (lock);
        running.erase (std::remove (running.begin(), running.end(), job), running.end());
    }
    changed.notify_all();
}

bool ThreadPool::removeAllJobs (bool interruptRunningJobs, int timeOutMilliseconds)
{
    std::vector<std::function<void()>> dropped;   // let go outside the lock
    std::unique_lock<std::mutex> l (lock);
    dropped.swap (waiting);
    auto waitedFor = running;
    if (interruptRunningJobs)
        for (auto& r : waitedFor) r->shouldExit = true;
    const auto done = [&]
    {
        for (auto& r : waitedFor)
            if (std::find (running.begin(), running.end(), r) != running.end()) return false;
        return true;
    };
    if (timeOutMilliseconds < 0) { changed.wait (l, done); return true; }
    return changed.wait_for (l, std::chrono::milliseconds (timeOutMilliseconds), done);
}

int ThreadPool::getNumJobs() const
{
    const std::lock_guard<std::mutex> l (lock);
    return (int) (waiting.size() + running.size());
}

bool ThreadPool::currentJobShouldExit() { return currentJobExit != nullptr && currentJobExit->load(); }

} // namespace kf
