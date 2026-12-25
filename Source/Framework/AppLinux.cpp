// kf::app on Linux (decision 0199, layer 7, piece 7; written again for Kalibre, 0201): a
// loop that polls what's watched, kf's messages on a socket pair among them. Kalibre's own
// windows read X's connection on a thread of their own and post to this loop
// (WindowLinux.cpp). docs/framework/app.md.
#include "App.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace kf::app
{
namespace
{
std::atomic<bool> quitCame { false };
volatile std::sig_atomic_t ctrlC = 0;   // Ctrl+C in the terminal

void onSignal (int which)
{
    if (which == SIGINT) ctrlC = 1;
}

// The files watched, each with what to call on the message thread when it has something
// to read. What's to be called is taken out under the lock and called after, so a call may
// watch or unwatch.
class Watched
{
public:
    void add (int fd, std::function<void()> call)
    {
        const std::lock_guard<std::recursive_mutex> l (lock);
        calls[fd] = std::make_shared<std::function<void()>> (std::move (call));
        const auto at = place (fd);
        if (at == polled.end() || at->fd != fd) polled.insert (at, { fd, POLLIN, 0 });
    }

    void remove (int fd)
    {
        const std::lock_guard<std::recursive_mutex> l (lock);
        calls.erase (fd);
        if (const auto at = place (fd); at != polled.end() && at->fd == fd) polled.erase (at);
    }

    // What's ready now, called; false if nothing was.
    bool callReady()
    {
        due.clear();
        {
            const std::lock_guard<std::recursive_mutex> l (lock);
            if (waitForAny (0))
                for (auto& p : polled)
                    if (std::exchange (p.revents, 0) != 0)
                        if (const auto found = calls.find (p.fd); found != calls.end()) due.push_back (found->second);
        }
        for (auto& call : due) (*call)();
        return ! due.empty();
    }

    // True when one has something, or the time ran out with something said (poll's answer
    // not 0).
    bool waitForAny (int timeoutMs)
    {
        const std::lock_guard<std::recursive_mutex> l (lock);
        return ::poll (polled.data(), (nfds_t) polled.size(), timeoutMs) != 0;
    }

private:
    using Call = std::shared_ptr<std::function<void()>>;

    std::vector<pollfd>::iterator place (int fd)   // kept in order of descriptor
    {
        return std::lower_bound (polled.begin(), polled.end(), fd, [] (const pollfd& p, int f) { return p.fd < f; });
    }

    std::recursive_mutex lock;   // a call may come back in
    std::map<int, Call> calls;
    std::vector<Call> due;
    std::vector<pollfd> polled;
};

Watched& watched()
{
    static auto* const w = new Watched();   // never deleted: a thread may watch as the program ends
    return *w;
}

int ends[2] { -1, -1 };   // the socket pair: [0] written to wake the loop, [1] read by it

// The messages' socket has a byte: messages for up to 100 ms, the byte read back once the
// queue has run dry.
void runMessages (int fd)
{
    const auto giveUpAt = std::chrono::steady_clock::now() + std::chrono::milliseconds (100);
    for (;;)
    {
        bool dry = false;
        const auto next = detail::pop (&dry);
        if (dry)
        {
            unsigned char byte;
            [[maybe_unused]] const auto n = ::read (fd, &byte, 1);
        }
        if (next == nullptr) return;
        detail::runItem (*next);
        if (std::chrono::steady_clock::now() > giveUpAt) return;
    }
}

// Something called (Ctrl+C quits first); false if nothing was ready and that was asked.
bool handleNext (bool onlyIfReady)
{
    for (;;)
    {
        if (ctrlC)
        {
            ctrlC = 0;
            quit();
        }
        if (watched().callReady()) return true;
        if (onlyIfReady) return false;
        watched().waitForAny (2000);
    }
}

struct QuitHere final : detail::Item
{
    void run() override { quitCame = true; }
};

void runLoop (int milliseconds)   // < 0: until quit
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds (milliseconds);
    while (! quitCame)
    {
        if (! handleNext (milliseconds >= 0)) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        if (milliseconds >= 0 && std::chrono::steady_clock::now() >= until) break;
    }
}
} // namespace

void system::start (int, const char*[])
{
    // Once: a second start changes nothing, so a test needn't know who began the loop.
    static bool started = false;
    if (std::exchange (started, true)) return;
    struct sigaction action {};
    sigemptyset (&action.sa_mask);
    action.sa_handler = onSignal;
    sigaction (SIGINT, &action, nullptr);
    if (::socketpair (AF_LOCAL, SOCK_STREAM, 0, ends) == 0)
        watched().add (ends[1], [] { runMessages (ends[1]); });
}

String system::commandLine (int argc, const char* argv[]) { return joinedArguments (argc, argv); }

void system::wake()
{
    if (ends[0] < 0) return;
    const unsigned char byte = 0xff;
    [[maybe_unused]] const auto n = ::write (ends[0], &byte, 1);
}

void system::runUntilQuit() { runLoop (-1); }
void system::runFor (int milliseconds) { runLoop (milliseconds); }

// Quit after what's waiting.
bool system::messageOpen() { return false; }

void system::stop()
{
    if (detail::push (std::make_shared<QuitHere>())) wake();
}

void system::unstop() { quitCame = false; }

bool system::watch (int descriptor, std::function<void (int)> ready)
{
    watched().add (descriptor, [ready = std::move (ready), descriptor] { ready (descriptor); });
    return true;
}

void system::unwatch (int descriptor) { watched().remove (descriptor); }

void setDockIconVisible (bool) {}

// On Linux a second copy just ends: it tells the first nothing.
void detail::broadcast (const String&) {}
void detail::listenForBroadcasts() {}
} // namespace kf::app
