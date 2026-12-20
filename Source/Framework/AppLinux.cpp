// kf::app on Linux (decision 0199, layer 7, piece 7): a loop polling what's
// watched, kf's messages on a socket pair among them, as JUCE's
// juce_Messaging_linux.cpp (its InternalMessageQueue and InternalRunLoop), step
// for step. Kalibre's own windows read X's connection on a thread of their own
// and post to this loop (WindowLinux.cpp). docs/framework/app.md.
#include "App.h"

#include <utility>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace kf::app
{
namespace
{
std::atomic<bool> quitReceived { false };     // JUCE's QuitMessage arrived
volatile std::sig_atomic_t keyboardBreak = 0;   // Ctrl+C in the terminal

void keyboardBreakHandler (int sig)
{
    if (sig == SIGINT) keyboardBreak = 1;
}

// JUCE's InternalRunLoop: each watched file's callback, called on the message
// thread when poll says it has something; taken out of the lock to be called,
// so a callback may watch or unwatch.
struct RunLoop
{
    using Shared = std::shared_ptr<std::function<void()>>;

    void add (int fd, std::function<void()> cb)
    {
        const std::lock_guard<std::recursive_mutex> l (lock);
        callbacks[fd] = std::make_shared<std::function<void()>> (std::move (cb));
        const auto at = find (fd);
        if (at == pfds.end() || at->fd != fd) pfds.insert (at, { fd, POLLIN, 0 });
    }
    void remove (int fd)
    {
        const std::lock_guard<std::recursive_mutex> l (lock);
        callbacks.erase (fd);
        const auto at = find (fd);
        if (at != pfds.end() && at->fd == fd) pfds.erase (at);
    }
    bool dispatchPending()
    {
        storage.clear();
        {
            const std::lock_guard<std::recursive_mutex> l (lock);
            if (sleepUntilNextEvent (0))
                for (auto& p : pfds)
                    if (std::exchange (p.revents, 0) != 0)
                        if (auto it = callbacks.find (p.fd); it != callbacks.end()) storage.push_back (it->second);
        }
        for (auto& fn : storage) (*fn)();
        return ! storage.empty();
    }
    bool sleepUntilNextEvent (int timeoutMs)
    {
        const std::lock_guard<std::recursive_mutex> l (lock);
        return ::poll (pfds.data(), (nfds_t) pfds.size(), timeoutMs) != 0;
    }

private:
    std::vector<pollfd>::iterator find (int fd)
    {
        return std::lower_bound (pfds.begin(), pfds.end(), fd, [] (const pollfd& p, int f) { return p.fd < f; });
    }
    std::recursive_mutex lock;   // JUCE's CriticalSection is re-entrant
    std::map<int, Shared> callbacks;
    std::vector<Shared> storage;
    std::vector<pollfd> pfds;
};

RunLoop& runLoop()
{
    static auto* r = new RunLoop();   // never deleted: a thread may watch as the program ends
    return *r;
}

int pipeEnds[2] { -1, -1 };   // JUCE's msgpipe: [0] written, [1] read

// JUCE's InternalMessageQueue's callback: messages for up to 100 ms, the byte
// read back when the queue has run dry.
void readMessages (int fd)
{
    const auto timeout = std::chrono::steady_clock::now() + std::chrono::milliseconds (100);
    for (;;)
    {
        bool drained = false;
        auto next = detail::pop (&drained);
        if (drained) { unsigned char x; [[maybe_unused]] auto n = ::read (fd, &x, 1); }
        if (next == nullptr) return;
        detail::runItem (*next);
        if (std::chrono::steady_clock::now() > timeout) return;
    }
}

// JUCE's dispatchNextMessageOnSystemQueue.
bool dispatchNextMessage (bool returnIfNoPendingMessages)
{
    for (;;)
    {
        if (keyboardBreak) { keyboardBreak = 0; quit(); }
        if (runLoop().dispatchPending()) break;
        if (returnIfNoPendingMessages) return false;
        runLoop().sleepUntilNextEvent (2000);
    }
    return true;
}

struct QuitItem final : detail::Item
{
    void run() override { quitReceived = true; }
};
} // namespace

void system::start (int, const char*[])
{
    // Started once: a second start changes nothing, as JUCE's ScopedJuceInitialiser_GUI
    // (numScopedInitInstances), so a test on Kalibre's own loop needn't know who began it.
    static bool started = false;
    if (std::exchange (started, true)) return;
    struct sigaction action {};
    sigemptyset (&action.sa_mask);
    action.sa_handler = keyboardBreakHandler;
    sigaction (SIGINT, &action, nullptr);
    if (::socketpair (AF_LOCAL, SOCK_STREAM, 0, pipeEnds) == 0)
        runLoop().add (pipeEnds[1], [] { readMessages (pipeEnds[1]); });
}

String system::commandLine (int argc, const char* argv[]) { return joinedArguments (argc, argv); }

void system::wake()
{
    if (pipeEnds[0] < 0) return;
    unsigned char x = 0xff;
    [[maybe_unused]] auto n = ::write (pipeEnds[0], &x, 1);
}

void system::runUntilQuit()
{
    while (! quitReceived)
        if (! dispatchNextMessage (false)) std::this_thread::sleep_for (std::chrono::milliseconds (1));
}

void system::runFor (int milliseconds)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (milliseconds);
    while (! quitReceived)
    {
        if (! dispatchNextMessage (milliseconds >= 0)) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        if (milliseconds >= 0 && std::chrono::steady_clock::now() >= end) break;
    }
}

void system::stop()
{
    if (detail::push (std::make_shared<QuitItem>())) wake();
}

void setDockIconVisible (bool) {}
void system::unstop() { quitReceived = false; }

bool system::watch (int descriptor, std::function<void (int)> ready)
{
    runLoop().add (descriptor, [ready = std::move (ready), descriptor] { ready (descriptor); });
    return true;
}

void system::unwatch (int descriptor) { runLoop().remove (descriptor); }

// As JUCE's: a second copy on Linux tells the first nothing (JUCE's broadcast was never written).
void detail::broadcast (const String&) {}
void detail::listenForBroadcasts() {}
} // namespace kf::app
