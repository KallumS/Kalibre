// A job for later on the message thread, as JUCE's MessageManager::callAsync
// runs one inside a plug-in (stage 6, 0199 layer 7, piece 4): on the Mac the
// main thread's queue; on Windows a hidden window's, on the thread that loaded
// the plug-in (the host's); on Linux a thread of the plug-in's own, as JUCE's
// is until a host gives it a run loop (Vst3.cpp hands its jobs to the host's
// once a window gives it one).
#include "Core.h"

#include <condition_variable>
#include <deque>
#include <mutex>

#if defined (__APPLE__)
 #include <dispatch/dispatch.h>
 #include <pthread.h>
#elif defined (_WIN32)
 #include <windows.h>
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
struct Loop
{
    std::mutex lock;
    std::condition_variable wake;
    std::deque<std::function<void()>> jobs;
    std::thread::id id;
    std::thread thread { [this]
    {
        std::unique_lock<std::mutex> l (lock);
        id = std::this_thread::get_id();
        for (;;)
        {
            wake.wait (l, [this] { return ! jobs.empty(); });
            auto job = std::move (jobs.front());
            jobs.pop_front();
            l.unlock();
            job();
            l.lock();
        }
    } };
    Loop() { thread.detach(); }
};
Loop& loop()
{
    static Loop* l = new Loop();   // never ended: a job may still be on its way as the plug-in goes
    return *l;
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
    {
        std::lock_guard<std::mutex> g (l.lock);
        l.jobs.push_back (std::move (job));
    }
    l.wake.notify_one();
}
#endif
} // namespace kaltest
