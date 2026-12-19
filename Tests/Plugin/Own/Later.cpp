// A job for later on the message thread, as JUCE's MessageManager::callAsync
// runs one inside a plug-in (stage 6, 0199 layer 7, piece 4): on the Mac the
// main thread's queue; on Windows a hidden window's, on the thread that loaded
// the plug-in (the host's); on Linux a thread of the plug-in's own, as JUCE's
// is until a host gives it a run loop, then the host's (RunLoopLinux.h, as
// JUCE's VST3 wrapper's EventHandler).
#include "Core.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>

#if defined (__APPLE__)
 #include <dispatch/dispatch.h>
 #include <pthread.h>
#elif defined (_WIN32)
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <unistd.h>
#endif

namespace kaltest
{
#if defined (__APPLE__)
void rememberMessageThread() {}
bool onMessageThread() { return pthread_main_np() != 0; }
void later (std::function<void()> job)
{
    auto* held = new std::function<void()> (std::move (job));
    dispatch_async_f (dispatch_get_main_queue(), held, [] (void* p)
    {
        auto* f = static_cast<std::function<void()>*> (p);
        (*f)();
        delete f;
    });
}
#elif defined (_WIN32)
// This plug-in's own file (each format's is a file of its own, its windows' classes its own).
HMODULE thisModule()
{
    HMODULE m = nullptr;
    GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) (void*) &thisModule, &m);
    return m;
}

namespace
{
#ifndef KT_VIEW_CLASS
 #define KT_VIEW_CLASS KalibreTestPluginView
#endif
#define KT_WIDEN2(x) L ## #x
#define KT_WIDEN(x) KT_WIDEN2(x)
#define KT_MESSAGE_CLASS KT_WIDEN (KT_VIEW_CLASS) L"Messages"
std::mutex lock;
std::deque<std::function<void()>> jobs;
HWND window = nullptr;
DWORD messageThread = 0;
constexpr UINT runJobs = WM_APP + 0x4b54;

LRESULT CALLBACK windowProc (HWND h, UINT message, WPARAM w, LPARAM l)
{
    if (message == runJobs)
    {
        for (;;)
        {
            std::function<void()> job;
            {
                std::lock_guard<std::mutex> g (lock);
                if (jobs.empty()) break;
                job = std::move (jobs.front());
                jobs.pop_front();
            }
            job();
        }
        return 0;
    }
    return DefWindowProcW (h, message, w, l);
}
} // namespace

void rememberMessageThread()
{
    std::lock_guard<std::mutex> g (lock);
    if (window != nullptr) return;
    messageThread = GetCurrentThreadId();
    WNDCLASSEXW c {};
    c.cbSize = sizeof c;
    c.lpfnWndProc = windowProc;
    c.hInstance = thisModule();
    c.lpszClassName = KT_MESSAGE_CLASS;
    RegisterClassExW (&c);
    window = CreateWindowExW (0, c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, c.hInstance, nullptr);
}
bool onMessageThread() { return messageThread != 0 && GetCurrentThreadId() == messageThread; }
void later (std::function<void()> job)
{
    {
        std::lock_guard<std::mutex> g (lock);
        jobs.push_back (std::move (job));
    }
    if (window != nullptr) PostMessageW (window, runJobs, 0, 0);
}
#else
namespace
{
// A thread of the plug-in's own, as JUCE's detail::MessageThread, until a host's run loop is
// given (RunLoopLinux.h): then, as JUCE's EventHandler, the host's thread is the message thread
// and the jobs wait for it, told by the pipe the host's run loop watches; the plug-in's thread
// takes them back once no run loop is left.
struct Loop
{
    std::mutex lock;
    std::deque<std::function<void()>> jobs;
    std::thread::id id;
    std::thread::id own;
    bool hostDriven = false;
    int pipeEnds[2] { -1, -1 };
    std::atomic<bool> stopping { false };
    // As JUCE's MessageThread::run: a job if one's waiting, else a millisecond's sleep, so a job
    // asked for in a block runs after it, not inside it (Build 895: the LV2's message came a block early).
    std::thread thread { [this]
    {
        {
            std::lock_guard<std::mutex> g (lock);
            own = id = std::this_thread::get_id();
        }
        while (! stopping.load())
        {
            std::function<void()> job;
            {
                std::lock_guard<std::mutex> g (lock);
                if (! hostDriven && ! jobs.empty())
                {
                    id = own;
                    job = std::move (jobs.front());
                    jobs.pop_front();
                }
            }
            if (job) job();
            else std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
    } };
    Loop()
    {
        if (pipe (pipeEnds) == 0)
            for (int e : pipeEnds) { fcntl (e, F_SETFL, fcntl (e, F_GETFL) | O_NONBLOCK); fcntl (e, F_SETFD, FD_CLOEXEC); }
    }
    // As JUCE's MessageThread, stopped and waited for when the plug-in goes (the library's
    // statics end before it's unloaded): left running, it woke into code no longer there
    // (Build 896, Linux: the LV2 tests crashed once the host let go of the plug-in).
    ~Loop()
    {
        stopping = true;
        if (thread.joinable()) thread.join();
        for (int e : pipeEnds) if (e >= 0) close (e);
    }
    void tell() { if (pipeEnds[1] >= 0) { const char c = 1; [[maybe_unused]] auto n = write (pipeEnds[1], &c, 1); } }
};
Loop& loop()
{
    static Loop l;
    return l;
}
} // namespace

void rememberMessageThread() { loop(); }
bool onMessageThread()
{
    auto& l = loop();
    std::lock_guard<std::mutex> g (l.lock);
    return std::this_thread::get_id() == l.id;
}
void later (std::function<void()> job)
{
    auto& l = loop();
    bool host = false;
    {
        std::lock_guard<std::mutex> g (l.lock);
        l.jobs.push_back (std::move (job));
        host = l.hostDriven;
    }
    if (host) l.tell();
}

int laterFd() { return loop().pipeEnds[0]; }
void hostLoopAttached (bool attached)
{
    auto& l = loop();
    {
        std::lock_guard<std::mutex> g (l.lock);
        l.hostDriven = attached;
        if (attached) l.id = std::this_thread::get_id();
    }
    if (attached) l.tell();     // jobs already waiting go to the host's thread now (none left: the plug-in's own again)
}
void runLaterJobs()
{
    auto& l = loop();
    char drained[64];
    while (read (l.pipeEnds[0], drained, sizeof drained) > 0) {}
    std::deque<std::function<void()>> now;
    {
        std::lock_guard<std::mutex> g (l.lock);
        if (! l.hostDriven) return;
        l.id = std::this_thread::get_id();   // as JUCE's onFDIsSet: the thread calling is the message thread
        now.swap (l.jobs);
    }
    for (auto& job : now) job();
}
#endif
} // namespace kaltest
