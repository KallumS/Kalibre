// kf::apart: see Apart.h and docs/framework/apart-channel.md (decision 0192).
#include "Apart.h"

#if defined (__APPLE__)
 #include <os/os_sync_wait_on_address.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#else
 #include <cerrno>
 #include <csignal>
 #include <fcntl.h>
 #include <poll.h>
 #include <spawn.h>
 #include <sys/mman.h>
#if defined (__linux__)
 #include <sys/prctl.h>
#endif
 #include <sys/socket.h>
 #include <sys/stat.h>
 #include <sys/wait.h>
 #include <unistd.h>
 #if defined (__APPLE__)
  #include <sys/event.h>
 #endif
 #if defined (__APPLE__)
  #include <mach-o/dyld.h>
 #endif
 extern char** environ;
#endif

#if defined (__APPLE__)
 #include <mach/mach.h>
 #include <mach/mach_time.h>
 #include <mach/thread_policy.h>
#elif ! defined (_WIN32)
 #include <pthread.h>
 #include <sched.h>
#endif

#if defined (__x86_64__) || defined (_M_X64)
 #include <immintrin.h>
#elif defined (_MSC_VER) && defined (_M_ARM64)
 #include <intrin.h>
#endif

namespace kf::apart
{
namespace
{
void pause()
{
#if defined (__x86_64__) || defined (_M_X64)
    _mm_pause();
#elif defined (__aarch64__) || defined (_M_ARM64)
 #if defined (_MSC_VER)
    __yield();
 #else
    asm volatile ("yield");
 #endif
#endif
}

#if ! defined (_WIN32)
std::string systemError (const char* what)
{
    return std::string (what) + ": " + std::strerror (errno);
}

void closeQuietly (int& fd)
{
    if (fd >= 0) ::close (fd);
    fd = -1;
}

void closeOnExec (int fd)
{
    ::fcntl (fd, F_SETFD, ::fcntl (fd, F_GETFD) | FD_CLOEXEC);
}
#else
std::string systemError (const char* what)
{
    return std::string (what) + ": Windows error " + std::to_string ((unsigned long) GetLastError());
}

void closeQuietly (HANDLE& h)
{
    if (h != nullptr) CloseHandle (h);
    h = nullptr;
}
#endif
} // namespace

int64_t nowMicros()
{
    return std::chrono::duration_cast<std::chrono::microseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool makeRealtime (int64_t periodMicros)
{
#if defined (__APPLE__)
    mach_timebase_info_data_t tb {};
    mach_timebase_info (&tb);
    auto ticks = [&] (int64_t micros) { return (uint32_t) ((double) micros * 1000.0 * tb.denom / tb.numer); };
    // As Core Audio's own threads ask: the whole period, most of it for computing, all of it the limit.
    thread_time_constraint_policy_data_t policy;
    policy.period = ticks (periodMicros);
    policy.computation = ticks (std::max<int64_t> (50, periodMicros / 2));
    policy.constraint = ticks (periodMicros);
    policy.preemptible = 1;
    return thread_policy_set (pthread_mach_thread_np (pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                              (thread_policy_t) &policy, THREAD_TIME_CONSTRAINT_POLICY_COUNT) == KERN_SUCCESS;
#elif defined (_WIN32)
    (void) periodMicros;
    return SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL) != 0;
#else
    (void) periodMicros;
    sched_param p {};
    p.sched_priority = std::max (1, sched_get_priority_max (SCHED_FIFO) - 10);
    return pthread_setschedparam (pthread_self(), SCHED_FIFO, &p) == 0;
#endif
}

//==============================================================================
Memory::~Memory() { release(); }

Memory::Memory (Memory&& o) noexcept { *this = std::move (o); }

Memory& Memory::operator= (Memory&& o) noexcept
{
    if (this != &o)
    {
        release();
        data_ = o.data_; size_ = o.size_; handle_ = o.handle_;
        o.data_ = nullptr; o.size_ = 0;
#if defined (_WIN32)
        o.handle_ = nullptr;
#else
        o.handle_ = -1;
#endif
    }
    return *this;
}

#if ! defined (_WIN32)
Memory Memory::create (size_t bytes, std::string& error)
{
    Memory m;
    // A name only for as long as it takes to open it: removed at once, so a crash leaves nothing behind.
    static std::atomic<int> made { 0 };
    const std::string name = "/kal" + std::to_string ((int) ::getpid()) + "-" + std::to_string (made++);
    const int fd = ::shm_open (name.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0) { error = systemError ("shared memory couldn't be made"); return m; }
    ::shm_unlink (name.c_str());
    closeOnExec (fd);
    if (::ftruncate (fd, (off_t) bytes) != 0) { error = systemError ("shared memory couldn't be sized"); ::close (fd); return m; }
    void* p = ::mmap (nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) { error = systemError ("shared memory couldn't be mapped"); ::close (fd); return m; }
    m.data_ = p; m.size_ = bytes; m.handle_ = fd;
    return m;
}

Memory Memory::adopt (NativeHandle fd, size_t bytes, std::string& error)
{
    Memory m;
    struct stat st {};
    if (::fstat (fd, &st) != 0 || (size_t) st.st_size < bytes) { error = "the shared memory handed over is missing or too small"; return m; }
    void* p = ::mmap (nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) { error = systemError ("shared memory couldn't be mapped"); return m; }
    closeOnExec (fd);
    m.data_ = p; m.size_ = bytes; m.handle_ = fd;
    return m;
}

void Memory::release()
{
    if (data_ != nullptr) ::munmap (data_, size_);
    data_ = nullptr; size_ = 0;
    closeQuietly (handle_);
}
#else
Memory Memory::create (size_t bytes, std::string& error)
{
    Memory m;
    SECURITY_ATTRIBUTES sa { sizeof (sa), nullptr, TRUE };   // inherited by the helper
    HANDLE h = CreateFileMappingW (INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE,
                                   (DWORD) ((unsigned long long) bytes >> 32), (DWORD) (bytes & 0xffffffffu), nullptr);
    if (h == nullptr) { error = systemError ("shared memory couldn't be made"); return m; }
    void* p = MapViewOfFile (h, FILE_MAP_ALL_ACCESS, 0, 0, bytes);
    if (p == nullptr) { error = systemError ("shared memory couldn't be mapped"); CloseHandle (h); return m; }
    m.data_ = p; m.size_ = bytes; m.handle_ = h;
    return m;
}

Memory Memory::adopt (NativeHandle h, size_t bytes, std::string& error)
{
    Memory m;
    void* p = MapViewOfFile (h, FILE_MAP_ALL_ACCESS, 0, 0, bytes);
    if (p == nullptr) { error = systemError ("the shared memory handed over couldn't be mapped"); return m; }
    m.data_ = p; m.size_ = bytes; m.handle_ = h;
    return m;
}

void Memory::release()
{
    if (data_ != nullptr) UnmapViewOfFile (data_);
    data_ = nullptr; size_ = 0;
    closeQuietly (handle_);
}
#endif

//==============================================================================
Doorbell::~Doorbell() { release(); }

Doorbell::Doorbell (Doorbell&& o) noexcept { *this = std::move (o); }

Doorbell& Doorbell::operator= (Doorbell&& o) noexcept
{
    if (this != &o)
    {
        release();
        ringEnd_ = o.ringEnd_; waitEnd_ = o.waitEnd_;
#if defined (_WIN32)
        process_ = o.process_; timer_ = o.timer_;
        o.ringEnd_ = o.waitEnd_ = o.process_ = o.timer_ = nullptr;
#else
        queue_ = o.queue_;
        o.ringEnd_ = o.waitEnd_ = o.queue_ = -1;
#endif
    }
    return *this;
}

#if ! defined (_WIN32)
// A pair of connected sockets, not a pipe: a ring to a process that has gone
// must not raise SIGPIPE (which would end Kalibre), and sockets can say so.
Doorbell Doorbell::create (std::string& error)
{
    Doorbell d;
    int fds[2];
    if (::socketpair (AF_UNIX, SOCK_STREAM, 0, fds) != 0) { error = systemError ("a doorbell couldn't be made"); return d; }
    for (int fd : fds)
    {
        closeOnExec (fd);
        ::fcntl (fd, F_SETFL, ::fcntl (fd, F_GETFL) | O_NONBLOCK);
       #if defined (__APPLE__)
        const int on = 1;
        ::setsockopt (fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof (on));
       #endif
    }
    d.waitEnd_ = fds[0];
    d.ringEnd_ = fds[1];
    return d;
}

Doorbell Doorbell::adoptRinging (NativeHandle fd)
{
    Doorbell d;
    closeOnExec (fd);
    ::fcntl (fd, F_SETFL, ::fcntl (fd, F_GETFL) | O_NONBLOCK);
   #if defined (__APPLE__)
    const int on = 1;
    ::setsockopt (fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof (on));
   #endif
    d.ringEnd_ = fd;
    return d;
}

Doorbell Doorbell::adoptWaiting (NativeHandle fd, NativeHandle)
{
    Doorbell d;
    closeOnExec (fd);
    ::fcntl (fd, F_SETFL, ::fcntl (fd, F_GETFL) | O_NONBLOCK);
    d.waitEnd_ = fd;
    return d;
}

bool Doorbell::valid() const { return ringEnd_ >= 0 || waitEnd_ >= 0; }

void Doorbell::ring()
{
    if (ringEnd_ < 0) return;
    const char b = 1;
   #if defined (__APPLE__)
    (void) ::send (ringEnd_, &b, 1, 0);
   #else
    (void) ::send (ringEnd_, &b, 1, MSG_NOSIGNAL | MSG_DONTWAIT);
   #endif
    // A full buffer (EAGAIN) means it has rung already; a gone process, nothing to wake.
}

Doorbell::Heard Doorbell::wait (int64_t micros)
{
    if (waitEnd_ < 0) return Heard::Gone;
    char buf[64];
    auto drain = [&]() -> int   // 1 rang, 0 nothing yet, -1 gone
    {
        int result = 0;
        for (;;)
        {
            const auto n = ::recv (waitEnd_, buf, sizeof (buf), 0);
            if (n > 0) { result = 1; continue; }
            if (n == 0) return -1;   // the other end closed: its process has gone
            if (errno == EINTR) continue;
            return result;           // EAGAIN: nothing more
        }
    };
    if (const int r = drain(); r != 0) return r > 0 ? Heard::Rang : Heard::Gone;
    if (micros <= 0) return Heard::TimedOut;
   #if defined (__APPLE__)
    // poll's timeout is in whole milliseconds on the Mac, so a shorter wait (a block of
    // 64 samples) was looking again and yielding: every waiting thread kept a core the
    // helpers needed (layer 5). A kqueue's wait is timed to the microsecond and sleeps.
    if (queue_ < 0)
    {
        queue_ = ::kqueue();
        if (queue_ >= 0)
        {
            closeOnExec (queue_);
            struct kevent add;
            EV_SET (&add, waitEnd_, EVFILT_READ, EV_ADD, 0, 0, nullptr);
            if (::kevent (queue_, &add, 1, nullptr, 0, nullptr) != 0) closeQuietly (queue_);
        }
    }
    if (queue_ >= 0)
    {
        struct kevent ev;
        const timespec t { (time_t) (micros / 1000000), (long) (micros % 1000000) * 1000 };
        const int n = ::kevent (queue_, nullptr, 0, &ev, 1, &t);
        if (n <= 0) return Heard::TimedOut;
        if (const int r = drain(); r != 0) return r > 0 ? Heard::Rang : Heard::Gone;
        return (ev.flags & (EV_EOF | EV_ERROR)) != 0 ? Heard::Gone : Heard::TimedOut;
    }
   #endif
    pollfd p { waitEnd_, POLLIN, 0 };
   #if defined (__linux__)
    const timespec t { (time_t) (micros / 1000000), (long) (micros % 1000000) * 1000 };
    const int n = ::ppoll (&p, 1, &t, nullptr);
   #else
    // poll's timeout is in milliseconds: Caller::call waits out what's left of a millisecond itself.
    const int n = ::poll (&p, 1, (int) (micros / 1000));
   #endif
    if (n <= 0) return Heard::TimedOut;
    if (const int r = drain(); r != 0) return r > 0 ? Heard::Rang : Heard::Gone;
    return (p.revents & (POLLHUP | POLLERR)) != 0 ? Heard::Gone : Heard::TimedOut;
}

void Doorbell::keepOnlyRinging() { closeQuietly (waitEnd_); }

int64_t Doorbell::overshootMicros()
{
   #if defined (__linux__)
    return 0;
   #else
    return 400;   // a kqueue wakes at once when rung, but up to ~350 us late when not (it was poll: whole milliseconds)
   #endif
}
void Doorbell::keepOnlyWaiting() { closeQuietly (ringEnd_); }
void Doorbell::watchProcess (NativeHandle) {}

void Doorbell::release()
{
    closeQuietly (ringEnd_);
    closeQuietly (waitEnd_);
    closeQuietly (queue_);
}
#else
Doorbell Doorbell::create (std::string& error)
{
    Doorbell d;
    SECURITY_ATTRIBUTES sa { sizeof (sa), nullptr, TRUE };
    HANDLE e = CreateEventW (&sa, FALSE, FALSE, nullptr);   // auto-reset: one ring wakes one wait
    if (e == nullptr) { error = systemError ("a doorbell couldn't be made"); return d; }
    d.ringEnd_ = e;
    // The same event both ways; only one handle is closed (release()).
    d.waitEnd_ = e;
    return d;
}

Doorbell Doorbell::adoptRinging (NativeHandle h) { Doorbell d; d.ringEnd_ = h; return d; }
Doorbell Doorbell::adoptWaiting (NativeHandle h, NativeHandle other) { Doorbell d; d.waitEnd_ = h; d.process_ = other; return d; }
bool Doorbell::valid() const { return ringEnd_ != nullptr || waitEnd_ != nullptr; }
void Doorbell::ring() { if (ringEnd_ != nullptr) SetEvent (ringEnd_); }

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
 #define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace
{
HANDLE highResolutionTimer()
{
    return CreateWaitableTimerExW (nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
}
}

int64_t Doorbell::overshootMicros()
{
    static const bool precise = [] { HANDLE t = highResolutionTimer(); if (t == nullptr) return false; CloseHandle (t); return true; }();
    return precise ? 1000 : 16000;
}

Doorbell::Heard Doorbell::wait (int64_t micros)
{
    if (waitEnd_ == nullptr) return Heard::Gone;
    HANDLE hs[3] { waitEnd_ };
    DWORD count = 1, timerAt = 99;
    const DWORD processAt = process_ != nullptr ? count : 99;
    if (process_ != nullptr) hs[count++] = process_;
    // Its own timeout counts the system's tick (up to 16 ms); a high-resolution timer
    // wakes it within a millisecond, so a short wait sleeps instead of yielding (layer 5).
    DWORD timeout = micros <= 0 ? 0 : (DWORD) (micros / 1000);
    if (micros > 0)
    {
        if (timer_ == nullptr) timer_ = highResolutionTimer();
        LARGE_INTEGER due;
        due.QuadPart = -micros * 10;   // relative, in 100 ns
        if (timer_ != nullptr && SetWaitableTimer (timer_, &due, 0, nullptr, nullptr, FALSE))
        {
            timerAt = count;
            hs[count++] = timer_;
            timeout = (DWORD) (micros / 1000) + 20;   // the timer wakes it; this only if it didn't
        }
    }
    const DWORD r = WaitForMultipleObjects (count, hs, FALSE, timeout);
    if (r == WAIT_OBJECT_0) return Heard::Rang;
    if (r == WAIT_OBJECT_0 + processAt) return Heard::Gone;
    if (r == WAIT_OBJECT_0 + timerAt || r == WAIT_TIMEOUT) return Heard::TimedOut;
    return Heard::Gone;
}

void Doorbell::keepOnlyRinging() {}
void Doorbell::keepOnlyWaiting() {}
void Doorbell::watchProcess (NativeHandle p) { process_ = p; }

void Doorbell::release()
{
    // One event behind both ends; the process handle belongs to the Helper (or, in the helper, is kept for good).
    HANDLE e = ringEnd_ != nullptr ? ringEnd_ : waitEnd_;
    if (e != nullptr) CloseHandle (e);
    if (timer_ != nullptr) CloseHandle (timer_);
    ringEnd_ = waitEnd_ = process_ = timer_ = nullptr;
}
#endif

//==============================================================================
Helper::~Helper()
{
    if (started() && ! ended_) stop();
#if defined (_WIN32)
    closeQuietly (process_);
#endif
}

Helper::Helper (Helper&& o) noexcept { *this = std::move (o); }

Helper& Helper::operator= (Helper&& o) noexcept
{
    if (this != &o)
    {
        if (started() && ! ended_) stop();
#if defined (_WIN32)
        closeQuietly (process_);
        process_ = o.process_; o.process_ = nullptr;
#else
        pid_ = o.pid_; o.pid_ = -1;
#endif
        exit_ = o.exit_; ended_ = o.ended_;
        o.ended_ = false;
    }
    return *this;
}

Helper Helper::start (const std::string& program, const std::vector<std::string>& arguments,
                      const Memory& memory, Doorbell& toHelper, Doorbell& toKalibre, std::string& error)
{
    return start (program, arguments, { Line { &memory, &toHelper, &toKalibre } }, error);
}

#if ! defined (_WIN32)
Helper Helper::start (const std::string& program, const std::vector<std::string>& arguments,
                      const std::vector<Line>& lines, std::string& error)
{
    Helper h;
    // Copied above the numbers they're handed over as first, so moving one into
    // place can never overwrite another that hasn't been moved yet.
    std::vector<int> high;
    for (auto& l : lines)
        for (int fd : { l.memory->handle(), l.toHelper->waitEnd(), l.toKalibre->ringEnd() })
            high.push_back (::fcntl (fd, F_DUPFD_CLOEXEC, 10 + 3 * (int) lines.size()));
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init (&actions);
    posix_spawnattr_t attr;
    posix_spawnattr_init (&attr);
   #if defined (__APPLE__)
    // Nothing of Kalibre's but what's handed over: every other descriptor closed in the helper.
    posix_spawnattr_setflags (&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
    for (int fd : { 0, 1, 2 }) posix_spawn_file_actions_addinherit_np (&actions, fd);
   #endif
    for (size_t i = 0; i < high.size(); ++i) posix_spawn_file_actions_adddup2 (&actions, high[i], 3 + (int) i);

    std::vector<std::string> strings { program };
    strings.insert (strings.end(), arguments.begin(), arguments.end());
    std::vector<char*> argv;
    for (auto& s : strings) argv.push_back (s.data());
    argv.push_back (nullptr);

    pid_t pid = -1;
    const int rc = ::posix_spawn (&pid, program.c_str(), &actions, &attr, argv.data(), environ);
    posix_spawn_file_actions_destroy (&actions);
    posix_spawnattr_destroy (&attr);
    for (int& fd : high) closeQuietly (fd);
    if (rc != 0) { errno = rc; error = systemError ("the helper couldn't be started"); return h; }
    h.pid_ = (int) pid;
    for (auto& l : lines) { l.toHelper->keepOnlyRinging(); l.toKalibre->keepOnlyWaiting(); }
    return h;
}

bool Helper::started() const { return pid_ > 0; }

bool Helper::running()
{
    if (! started() || ended_) return false;
    int status = 0;
    const pid_t r = ::waitpid ((pid_t) pid_, &status, WNOHANG);
    if (r == 0) return true;
    ended_ = true;
    exit_ = r < 0 ? -1 : WIFEXITED (status) ? WEXITSTATUS (status) : WIFSIGNALED (status) ? -WTERMSIG (status) : -1;
    return false;
}

void Helper::stop()
{
    if (! started() || ended_ || ! running()) return;
    ::kill ((pid_t) pid_, SIGKILL);
    int status = 0;
    while (::waitpid ((pid_t) pid_, &status, 0) < 0 && errno == EINTR) {}
    ended_ = true;
    exit_ = WIFEXITED (status) ? WEXITSTATUS (status) : WIFSIGNALED (status) ? -WTERMSIG (status) : -1;
}

int Helper::exitCode() { running(); return exit_; }
NativeHandle Helper::process() const { return -1; }
int Helper::processId() const { return pid_; }

HandedOver handedOver (const std::vector<std::string>&, int line, int) { return { 3 + 3 * line, 4 + 3 * line, 5 + 3 * line, -1 }; }

std::string thisProgram()
{
   #if defined (__APPLE__)
    char path[4096];
    uint32_t size = sizeof (path);
    if (_NSGetExecutablePath (path, &size) == 0)
        if (char* real = ::realpath (path, nullptr)) { std::string s (real); ::free (real); return s; }
    return {};
   #else
    char path[4096];
    const auto n = ::readlink ("/proc/self/exe", path, sizeof (path) - 1);
    return n > 0 ? std::string (path, (size_t) n) : std::string();
   #endif
}
#else
namespace
{
std::wstring wide (const std::string& s)
{
    if (s.empty()) return {};
    const int n = MultiByteToWideChar (CP_UTF8, 0, s.data(), (int) s.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, s.data(), (int) s.size(), w.data(), n);
    return w;
}

std::wstring quoted (const std::wstring& a)
{
    if (! a.empty() && a.find_first_of (L" \t\"") == std::wstring::npos) return a;
    std::wstring q = L"\"";
    size_t slashes = 0;
    for (wchar_t c : a)
    {
        if (c == L'\\') { ++slashes; continue; }
        if (c == L'"') q.append (slashes * 2 + 1, L'\\');
        else q.append (slashes, L'\\');
        slashes = 0;
        q += c;
    }
    q.append (slashes * 2, L'\\');
    return q + L"\"";
}
} // namespace

Helper Helper::start (const std::string& program, const std::vector<std::string>& arguments,
                      const std::vector<Line>& lines, std::string& error)
{
    Helper h;
    // Kalibre's own process, for the helper to notice its going.
    HANDLE self = nullptr;
    DuplicateHandle (GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &self, SYNCHRONIZE, TRUE, 0);
    std::wstring line = quoted (wide (program));
    for (auto& a : arguments) line += L" " + quoted (wide (a));
    std::vector<HANDLE> handles;
    for (auto& l : lines)
        for (HANDLE x : { (HANDLE) l.memory->handle(), (HANDLE) l.toHelper->waitEnd(), (HANDLE) l.toKalibre->ringEnd() })
            handles.push_back (x);
    handles.push_back (self);
    for (HANDLE x : handles)
        line += L" " + std::to_wstring ((unsigned long long) (uintptr_t) x);
    STARTUPINFOW si {};
    si.cb = sizeof (si);
    PROCESS_INFORMATION pi {};
    const BOOL ok = CreateProcessW (nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (self != nullptr) CloseHandle (self);
    if (! ok) { error = systemError ("the helper couldn't be started"); return h; }
    CloseHandle (pi.hThread);
    h.process_ = pi.hProcess;
    for (auto& l : lines) { l.toHelper->keepOnlyRinging(); l.toKalibre->keepOnlyWaiting(); l.toKalibre->watchProcess (pi.hProcess); }
    return h;
}

bool Helper::started() const { return process_ != nullptr; }

bool Helper::running()
{
    if (! started() || ended_) return false;
    if (WaitForSingleObject (process_, 0) == WAIT_TIMEOUT) return true;
    DWORD code = 0;
    GetExitCodeProcess (process_, &code);
    exit_ = (int) code;
    ended_ = true;
    return false;
}

void Helper::stop()
{
    if (! started() || ended_ || ! running()) return;
    TerminateProcess (process_, 1);
    WaitForSingleObject (process_, INFINITE);
    running();
}

int Helper::exitCode() { running(); return exit_; }
NativeHandle Helper::process() const { return process_; }
int Helper::processId() const { return process_ != nullptr ? (int) GetProcessId (process_) : -1; }

HandedOver handedOver (const std::vector<std::string>& args, int line, int lines)
{
    HandedOver h;
    const size_t total = 3 * (size_t) lines + 1;
    if (args.size() < total) return h;
    auto at = [&] (size_t index) { return (HANDLE) (uintptr_t) std::stoull (args[args.size() - total + index]); };
    h.memory = at (3 * (size_t) line); h.toHelper = at (3 * (size_t) line + 1); h.toKalibre = at (3 * (size_t) line + 2);
    h.kalibre = at (total - 1);
    return h;
}

std::string thisProgram()
{
    wchar_t path[32768];
    const DWORD n = GetModuleFileNameW (nullptr, path, 32768);
    if (n == 0) return {};
    const int bytes = WideCharToMultiByte (CP_UTF8, 0, path, (int) n, nullptr, 0, nullptr, nullptr);
    std::string s ((size_t) bytes, '\0');
    WideCharToMultiByte (CP_UTF8, 0, path, (int) n, s.data(), bytes, nullptr, nullptr);
    return s;
}
#endif

//==============================================================================
Caller::Caller (Memory& m, Doorbell& h, Doorbell& k) : header (headerOf (m)), toHelper (h), toKalibre (k)
{
    header.magic = Header::expectedMagic;
    header.version = Header::currentVersion;
}

// The Mac (14.4 on): the helper sleeps on the request's number itself and is woken there,
// ~8 us for Kalibre where a socket's ring is ~11 (measured on an M-series Mac). The doorbell
// stays, for knowing when Kalibre has gone, and for older systems. Kalibre and its helpers are
// the same program on the same Mac, so both sides always agree on which.
namespace
{
bool wakesByAddress()
{
   #if defined (__APPLE__)
    if (__builtin_available (macOS 14.4, *)) return true;
   #endif
    return false;
}

void wakeHelper (Header& h, Doorbell& bell)
{
   #if defined (__APPLE__)
    if (__builtin_available (macOS 14.4, *))
    {
        os_sync_wake_by_address_any (&h.request, sizeof (uint32_t), OS_SYNC_WAKE_BY_ADDRESS_SHARED);
        return;
    }
   #endif
    (void) h;
    bell.ring();
}

// The helper asleep until the request's number moves from `seen`, at most `micros`.
void sleepOnRequest (Header& h, uint32_t seen, int64_t micros)
{
   #if defined (__APPLE__)
    if (__builtin_available (macOS 14.4, *))
    {
        os_sync_wait_on_address_with_timeout (&h.request, seen, sizeof (uint32_t), OS_SYNC_WAIT_ON_ADDRESS_SHARED,
                                              OS_CLOCK_MACH_ABSOLUTE_TIME, (uint64_t) micros * 1000);
        return;
    }
   #endif
    (void) h; (void) seen; (void) micros;
}
} // namespace

Caller::Result Caller::call (int64_t deadlineMicros, int64_t spinMicros)
{
    ++number;
    header.request.store (number, std::memory_order_seq_cst);
    if (header.helperAsleep.load (std::memory_order_seq_cst) != 0) wakeHelper (header, toHelper);
    return await (deadlineMicros, spinMicros);
}

Caller::Result Caller::catchUp (int64_t deadlineMicros)
{
    if (answered()) return Result::Answered;
    return await (deadlineMicros, 0);
}

Caller::Result Caller::await (int64_t deadlineMicros, int64_t spinMicros)
{
    const int64_t start = nowMicros(), deadline = start + deadlineMicros;
    static thread_local int nested = 0;
    for (;;)
    {
        if (header.answer.load (std::memory_order_acquire) == number) return Result::Answered;
        const int64_t now = nowMicros();
        if (now >= deadline)
            return toKalibre.wait (0) == Doorbell::Heard::Gone ? Result::Gone : Result::Late;
        if (whileWaiting.run != nullptr && nested < mostNested)
        {
            ++nested;
            const bool did = whileWaiting.run (whileWaiting.context);
            --nested;
            if (did) { lentMicros += nowMicros() - now; continue; }
        }
        if (now - start < spinMicros) { pause(); continue; }
        const int64_t left = deadline - now;
        // Closer to the deadline than the system's wait can be trusted not to
        // overshoot, this thread looks again and yields instead.
        static const int64_t trusted = Doorbell::overshootMicros();
        if (left >= trusted)
        {
            // Asleep: said first, then looked at once more, so an answer given meanwhile rings.
            header.kalibreAsleep.store (1, std::memory_order_seq_cst);
            if (header.answer.load (std::memory_order_seq_cst) == number) { header.kalibreAsleep.store (0, std::memory_order_relaxed); continue; }
            const auto heard = toKalibre.wait (left - trusted);
            header.kalibreAsleep.store (0, std::memory_order_relaxed);
            if (heard == Doorbell::Heard::Gone && header.answer.load (std::memory_order_acquire) != number)
                return Result::Gone;
        }
        else
        {
            if (toKalibre.wait (0) == Doorbell::Heard::Gone && header.answer.load (std::memory_order_acquire) != number)
                return Result::Gone;
            std::this_thread::yield();
        }
    }
}

Caller::Result Caller::waitForHelper (int64_t timeoutMicros)
{
    const int64_t deadline = nowMicros() + timeoutMicros;
    while (header.helperReady.load (std::memory_order_acquire) == 0)
    {
        const int64_t left = deadline - nowMicros();
        if (left <= 0) return Result::Late;
        if (toKalibre.wait (std::min<int64_t> (left, 100000)) == Doorbell::Heard::Gone
            && header.helperReady.load (std::memory_order_acquire) == 0)
            return Result::Gone;
    }
    return Result::Answered;
}

void Caller::askToStop()
{
    header.stop.store (1, std::memory_order_seq_cst);
    wakeHelper (header, toHelper);
    toHelper.ring();
}

//==============================================================================
Answerer::Answerer (Memory& m, Doorbell& h, Doorbell& k) : header (headerOf (m)), toHelper (h), toKalibre (k)
{
   #if defined (__linux__)
    // No core dump if the helper crashes: the system's crash reporter (Ubuntu's apport)
    // can take seconds writing one, and until it's done the helper's doorbell stays
    // open, so Kalibre would hear of the crash only at the call's deadline (CI, 12
    // December: 4.9 s of 5). The helper's own report says what went wrong (layer 4).
    ::prctl (PR_SET_DUMPABLE, 0, 0, 0, 0);
   #endif
}

void Answerer::ready()
{
    header.helperReady.store (1, std::memory_order_release);
    toKalibre.ring();
}

Answerer::Next Answerer::next()
{
    const int64_t spinUntil = nowMicros() + 50;
    for (;;)
    {
        if (header.stop.load (std::memory_order_acquire) != 0) return Next::Stop;
        const uint32_t r = header.request.load (std::memory_order_acquire);
        if (r != number) { number = r; return Next::Call; }   // a call skipped while late is never answered: only the newest counts
        if (nowMicros() < spinUntil) { pause(); continue; }
        // Asleep: said first, then looked at once more, so a call made meanwhile wakes it.
        header.helperAsleep.store (1, std::memory_order_seq_cst);
        if (header.request.load (std::memory_order_seq_cst) != number || header.stop.load() != 0)
        {
            header.helperAsleep.store (0, std::memory_order_relaxed);
            continue;
        }
        Doorbell::Heard heard;
        if (wakesByAddress())
        {
            sleepOnRequest (header, number, 100000);   // Kalibre gone is seen by the doorbell, within 0.1 s
            heard = toHelper.wait (0);
        }
        else
            heard = toHelper.wait (1000000);
        header.helperAsleep.store (0, std::memory_order_relaxed);
        if (heard == Doorbell::Heard::Gone) return Next::Gone;
    }
}

void Answerer::answered()
{
    header.answer.store (number, std::memory_order_seq_cst);
    if (header.kalibreAsleep.load (std::memory_order_seq_cst) != 0) toKalibre.ring();
}
} // namespace kf::apart
