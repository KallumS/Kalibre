// Kalibre's own application and message loop (kf::app, decision 0199, layer 7,
// piece 7) against JUCE's MessageManager: the same scenes played on JUCE's loop
// and on Kalibre's own, side by side in this program, with the same answers.
// What JUCE's loop did is kept, a file per system (References/app/), for a
// program with no JUCE, which runs on Kalibre's own loop throughout (piece 8,
// step e).
#include "Check.h"
#include "App.h"
#include "BuiltFor.h"
#include "Folders.h"
#include "Messages.h"
#include "References.h"
#include "Threads.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#if KF_MAC || KF_LINUX
 #include <sys/wait.h>
 #include <unistd.h>
#elif KF_WINDOWS
 #include <windows.h>
#endif

namespace
{
namespace refs = kal::testing::references;

// kf's messages on Kalibre's own loop while it's here, on JUCE's (the tests') after: in
// a program without JUCE, on Kalibre's own throughout (started once, by the program).
struct OnKalibresLoop
{
    OnKalibresLoop() : was (kf::messages::getLoop())
    {
        static bool started = false;
        if (! started) { kf::app::system::start (0, nullptr); started = true; }
        kf::app::system::becomeMessageThread();
        kf::messages::setLoop (&kf::app::system::loop());
    }
    ~OnKalibresLoop()
    {
        kf::messages::runDispatchLoopUntil (20);
        kf::messages::setLoop (was);
    }
    kf::messages::Loop* was;
};

double nowMs() { return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now().time_since_epoch()).count(); }

template <typename Done>
void runUntil (Done done, int mostMs = 3000)
{
    const auto end = nowMs() + mostMs;
    while (! done() && nowMs() < end) kf::messages::runDispatchLoopUntil (5);
}

struct Update final : kf::AsyncUpdater
{
    std::function<void()> f;
    void handleAsyncUpdate() override { f(); }
};

// What one scene does, as words: the same on both loops.
std::vector<std::string> scene (bool kalibres)
{
    std::optional<OnKalibresLoop> on;
    if (kalibres) on.emplace();
    std::mutex m;
    std::vector<std::string> log;
    auto note = [&] (std::string s) { const std::lock_guard<std::mutex> l (m); log.push_back (std::move (s)); };
    auto noted = [&] { const std::lock_guard<std::mutex> l (m); return log.size(); };

    // From the message thread, in order; one posted while running comes after what waited.
    Update u;
    u.f = [&] { note ("the async update"); };
    kf::messages::post ([&] { note ("a"); });
    kf::messages::post ([&] { note ("b"); kf::messages::post ([&] { note ("c, posted by b"); }); });
    u.triggerAsyncUpdate();
    kf::messages::post ([&] { note ("d"); });
    u.triggerAsyncUpdate();
    u.triggerAsyncUpdate();
    runUntil ([&] { return noted() >= 5; });
    kf::messages::runDispatchLoopUntil (30);
    note (kf::messages::isThisTheMessageThread() ? "here is the message thread" : "here isn't the message thread");

    // From four threads at once: all of them, each thread's in its own order, on the message thread.
    std::vector<std::pair<int, int>> got;
    std::atomic<int> offThread { 0 }, finished { 0 };
    for (int who = 0; who < 4; ++who)
        kf::Thread::launch ([&, who]
        {
            for (int i = 0; i < 300; ++i)
                kf::messages::post ([&, who, i] { if (! kf::messages::isThisTheMessageThread()) ++offThread; got.push_back ({ who, i }); });
            note (std::string ("a thread posts from the message thread: ") + (kf::messages::isThisTheMessageThread() ? "yes" : "no"));
            ++finished;
        });
    runUntil ([&] { return finished == 4 && got.size() >= 1200; }, 10000);
    int next[4] = {};
    bool inOrder = true;
    for (auto [who, i] : got) { inOrder = inOrder && i == next[who]; next[who] = i + 1; }
    note ("from the threads: " + std::to_string (got.size()) + (inOrder ? ", each in order" : ", out of order") + ", "
          + std::to_string (offThread.load()) + " off the message thread");

    // An async update asked for on another thread comes once.
    int updates = 0;
    u.f = [&] { ++updates; };
    std::thread ([&] { for (int i = 0; i < 50; ++i) u.triggerAsyncUpdate(); }).join();
    runUntil ([&] { return updates > 0; });
    kf::messages::runDispatchLoopUntil (30);
    note ("an update asked for 50 times on a thread came " + std::to_string (updates) + " time(s)");

    // The message thread held from another thread: after what was queued before.
    std::atomic<bool> released { false };
    kf::messages::post ([&] { note ("queued before the lock"); });
    std::thread holder ([&]
    {
        kf::messages::MessageThreadLock lock;
        note (lock.lockWasGained() ? "the lock held the message thread" : "the lock failed");
        note (std::string ("held, it counts as the message thread: ") + (kf::messages::currentThreadHoldsMessageThread() ? "yes" : "no"));
        released = true;
    });
    runUntil ([&] { return released.load(); });
    holder.join();
    kf::messages::runDispatchLoopUntil (20);

    // How long runDispatchLoopUntil runs for.
    const auto t0 = nowMs();
    kf::messages::runDispatchLoopUntil (150);
    const auto took = nowMs() - t0;
    note (std::string ("runDispatchLoopUntil (150) ran ") + (took >= 149 && took < 400 ? "about 150 ms" : "for " + std::to_string (took) + " ms"));
    return log;
}

struct Ticks final : kf::Timer
{
    int count = 0, offThread = 0;
    std::vector<double> at;   // when each call came (ms)
    void timerCallback() override { ++count; at.push_back (nowMs()); if (! kf::messages::isThisTheMessageThread()) ++offThread; }
};

// The gaps between a timer's calls, and how long a message posted from another thread waits
// to be run: Linux's own loop gave 70 and 15 calls where JUCE's gave 99 and 19 in some runs
// (Builds 909, 912, 913), not others (911), to be told apart.
void describeGaps (const char* loop, const Ticks& fast)
{
    std::vector<double> gaps;
    for (size_t i = 1; i < fast.at.size(); ++i) gaps.push_back (fast.at[i] - fast.at[i - 1]);
    if (gaps.empty()) return;
    std::sort (gaps.begin(), gaps.end());
    std::printf ("    %s: the 10 ms timer's gaps: least %.1f, median %.1f, most %.1f ms\n", loop, gaps.front(), gaps[gaps.size() / 2], gaps.back());
}

void describePostWait (const char* loop)
{
    struct Waits { std::mutex m; std::vector<double> waits; };
    const auto w = std::make_shared<Waits>();   // held by each message too: one run late finds it
    auto& waits = w->waits;
    auto& m = w->m;
    std::atomic<bool> stop { false };
    std::thread poster ([&]
    {
        for (int i = 0; i < 40 && ! stop; ++i)
        {
            const auto sent = nowMs();
            kf::messages::post ([w, sent] { const std::lock_guard<std::mutex> l (w->m); w->waits.push_back (nowMs() - sent); });
            std::this_thread::sleep_for (std::chrono::milliseconds (7));
        }
    });
    const auto end = nowMs() + 400;
    while (nowMs() < end) kf::messages::runDispatchLoopUntil (5);
    stop = true;
    poster.join();
    kf::messages::runDispatchLoopUntil (20);
    const std::lock_guard<std::mutex> l (m);
    if (waits.empty()) { std::printf ("    %s: no posted message was run\n", loop); return; }
    std::sort (waits.begin(), waits.end());
    std::printf ("    %s: %zu posted messages waited: least %.2f, median %.2f, most %.2f ms\n", loop, waits.size(), waits.front(), waits[waits.size() / 2], waits.back());
}

// A timer's calls in a second at each rate, on one loop.
std::vector<int> ticks (bool kalibres)
{
    std::optional<OnKalibresLoop> on;
    if (kalibres) on.emplace();
    std::vector<int> counts;
    Ticks fast, slow;
    fast.startTimer (10);
    slow.startTimer (50);
    const auto end = nowMs() + 1000;
    while (nowMs() < end) kf::messages::runDispatchLoopUntil (5);
    fast.stopTimer();
    slow.stopTimer();
    describeGaps (kalibres ? "Kalibre's loop" : "JUCE's loop", fast);
    describePostWait (kalibres ? "Kalibre's loop" : "JUCE's loop");
    counts.push_back (fast.count);
    counts.push_back (slow.count);
    counts.push_back (fast.offThread + slow.offThread);
    return counts;
}
} // namespace

TEST ("kf::app (0199 layer 7, piece 7): Kalibre's own message loop runs what's posted as JUCE's does: in order, one posted while running after what waited, an async update once, from several threads, the message thread held after what was queued, and runDispatchLoopUntil's time")
{
   #if KALIBRE_TESTS_ASK_JUCE
    const auto juceLive = scene (false);
   #else
    const std::vector<std::string> juceLive;
   #endif
    const auto theirs = refs::juceWordsOnThisSystem ("app/loop", juceLive);
    const auto mine = scene (true);
    CHECK_EQ (mine.size(), theirs.size());
    for (size_t i = 0; i < std::max (mine.size(), theirs.size()); ++i)
    {
        const auto a = i < theirs.size() ? theirs[i] : "(nothing)";
        const auto b = i < mine.size() ? mine[i] : "(nothing)";
        if (a != b) std::printf ("    %zu: JUCE's: %s / Kalibre's: %s\n", i, a.c_str(), b.c_str());
        CHECK (a == b);
    }
}

TEST ("kf::app (0199 layer 7, piece 7): kf's timers on Kalibre's own loop are called as often as on JUCE's, at 10 and 50 ms, on the message thread")
{
    // JUCE's counts, kept when recording: they're times, a few apart each run, so held
    // within the same share as when JUCE's ran beside Kalibre's.
   #if KALIBRE_TESTS_ASK_JUCE
    const auto theirs = ticks (false);
    if (refs::recording())
        refs::keepText (refs::perSystem ("app/timers"), kf::String (std::to_string (theirs[0]) + " " + std::to_string (theirs[1]) + " " + std::to_string (theirs[2])));
   #else
    std::vector<int> theirs;
    {
        std::istringstream in (refs::kept (refs::perSystem ("app/timers")).toStdString());
        for (int n; in >> n;) theirs.push_back (n);
    }
    CHECK_EQ (theirs.size(), (size_t) 3);
    theirs.resize (3);
   #endif
    const auto mine = ticks (true);
    std::printf ("    in a second, JUCE's loop: %d at 10 ms, %d at 50 ms; Kalibre's: %d and %d\n", theirs[0], theirs[1], mine[0], mine[1]);
    CHECK (std::abs (mine[0] - theirs[0]) <= theirs[0] / 5 + 2);
    CHECK (std::abs (mine[1] - theirs[1]) <= 2);
    CHECK_EQ (mine[2], 0);
    CHECK_EQ (theirs[2], 0);
}

TEST ("kf::app (0199 layer 7, piece 7): once quit is asked, nothing more is posted and the loop doesn't run, as JUCE's after its quit message")
{
    OnKalibresLoop on;
    int ran = 0;
    CHECK (kf::messages::post ([&] { ++ran; }));
    kf::messages::runDispatchLoopUntil (30);
    CHECK_EQ (ran, 1);
    kf::app::quit();
    CHECK (kf::app::isQuitting());
    CHECK (! kf::messages::post ([&] { ++ran; }));   // as JUCE's MessageBase::post once quit was posted
    kf::messages::runDispatchLoopUntil (50);
    const auto t0 = nowMs();
    kf::messages::runDispatchLoopUntil (300);
    CHECK (nowMs() - t0 < 200);   // stopped: it returns
    CHECK_EQ (ran, 1);
    kf::app::detail::unquitForTests();
    CHECK (kf::messages::post ([&] { ++ran; }));
    runUntil ([&] { return ran == 2; });
    CHECK_EQ (ran, 2);
}

TEST ("kf::app (0199 layer 7, piece 7): the command line is the arguments as JUCE joined them, each with a space in quotes")
{
    const char* args[] = { "Kalibre", "/Users/me/My Songs/a b.kalibre", "--flag", "\"already quoted\"" };
    CHECK_EQ (kf::app::joinedArguments (4, args), kf::String ("\"/Users/me/My Songs/a b.kalibre\" --flag \"already quoted\""));
    CHECK_EQ (kf::app::joinedArguments (1, args), kf::String());
}

TEST ("kf::app (0199 layer 7, piece 7): one Kalibre at a time: the lock in Kalibre's own folder is held against another program, and let go")
{
    kf::app::detail::forTests (nullptr, "KalibreLockTest");
    const auto lockFile = kf::folders::support().getChildFile ("KalibreLockTest.lock");
    CHECK (lockFile.getFullPathName().startsWith (kf::folders::movedTo().getFullPathName()));   // never the musician's own folder
    auto anotherProgramGetsIt = [&]
    {
       #if KF_MAC || KF_LINUX
        const pid_t child = fork();
        if (child == 0) _exit (kf::app::detail::lockForTests() ? 1 : 0);
        int status = 0;
        waitpid (child, &status, 0);
        return WIFEXITED (status) && WEXITSTATUS (status) == 1;
       #elif KF_WINDOWS
        const std::string u = lockFile.getFullPathName().toStdString();
        std::wstring w ((size_t) MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0), L'\0');
        MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), (int) w.size());
        const HANDLE h = CreateFileW (w.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        CloseHandle (h);
        return true;
       #endif
    };
    CHECK (kf::app::detail::lockForTests());
    CHECK (lockFile.existsAsFile());
    CHECK (! anotherProgramGetsIt());
    kf::app::detail::releaseForTests();
    CHECK (anotherProgramGetsIt());
    kf::app::detail::forTests (nullptr, {});
}

namespace
{
struct Heard final : kf::app::Application
{
    kf::String getApplicationName() override { return "KalibreHandOnTest"; }
    void initialise (const kf::String&) override {}
    void shutdown() override {}
    void anotherInstanceStarted (const kf::String& line) override { got.push_back (line); }
    std::vector<kf::String> got;
};
} // namespace

TEST ("kf::app (0199 layer 7, piece 7): a second copy's command line reaches the first's anotherInstanceStarted on the Mac, as JUCE's broadcast; another app's isn't taken")
{
   #if KF_MAC
    OnKalibresLoop on;
    Heard app;
    kf::app::detail::forTests (&app, app.getApplicationName());
    kf::app::detail::listenForBroadcasts();
    kf::app::detail::broadcast ("SomeOtherApp/x.kalibre");
    kf::app::detail::broadcast ("KalibreHandOnTest/\"/Users/me/a b.kalibre\"");
    runUntil ([&] { return ! app.got.empty(); });
    kf::messages::runDispatchLoopUntil (100);
    CHECK_EQ (app.got.size(), (size_t) 1);
    if (! app.got.empty()) CHECK_EQ (app.got.front(), kf::String ("\"/Users/me/a b.kalibre\""));
    kf::app::detail::forTests (nullptr, {});
   #endif
}

TEST ("kf::app (0199 layer 7, piece 7): a file watched on the loop is read on the message thread when it has something, on Linux, as JUCE's LinuxEventLoop; neither loop watches elsewhere")
{
    for (bool kalibres : { false, true })
    {
        std::optional<OnKalibresLoop> on;
        if (kalibres) on.emplace();
       #if KF_LINUX
        int ends[2];
        CHECK (pipe (ends) == 0);
        int calls = 0, onThread = 0, which = -1;
        CHECK (kf::messages::watchFile (ends[0], [&] (int fd)
        {
            ++calls;
            which = fd;
            onThread += kf::messages::isThisTheMessageThread() ? 1 : 0;
            char c;
            (void) ::read (fd, &c, 1);
        }));
        kf::messages::runDispatchLoopUntil (50);
        CHECK_EQ (calls, 0);
        const char c = 1;
        (void) ::write (ends[1], &c, 1);
        runUntil ([&] { return calls > 0; });
        CHECK_EQ (calls, 1);
        CHECK_EQ (which, ends[0]);
        CHECK_EQ (onThread, 1);
        kf::messages::unwatchFile (ends[0]);
        (void) ::write (ends[1], &c, 1);
        kf::messages::runDispatchLoopUntil (50);
        CHECK_EQ (calls, 1);
        ::close (ends[0]);
        ::close (ends[1]);
       #else
        CHECK (! kf::messages::watchFile (0, [] (int) {}));
       #endif
    }
}
