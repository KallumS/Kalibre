// kf::Thread, WaitableEvent, messages, Timer, AsyncUpdater and ChangeBroadcaster
// (decision 0194, layer 4 of stage 3), on their own, with kf's own message loop
// (this thread runs it). Against JUCE's: Tests/App/TestOwnThreads.cpp.
#include "Check.h"
#include "Messages.h"
#include "Locks.h"

#include <atomic>
#include <chrono>
#include <string>
#include <vector>

#if ! defined (_WIN32)
 #include <pthread.h>
#endif

using namespace kf;

namespace
{
double msSince (std::chrono::steady_clock::time_point t)
{
    return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count();
}

struct Waiter final : public Thread
{
    Waiter() : Thread ("kf test waiter") {}
    ~Waiter() override { stopThread (5000); }
    void run() override
    {
        me = getCurrentThread();
        id = getCurrentThreadId();
       #if ! defined (_WIN32)
        char n[64] = {};
        pthread_getname_np (pthread_self(), n, sizeof (n));
        name = n;
       #endif
        started.signal();
        while (! threadShouldExit())
        {
            if (wait (5000)) ++notified;
            sawExit = currentThreadShouldExit();
        }
    }
    WaitableEvent started;
    std::atomic<Thread*> me { nullptr };
    std::atomic<ThreadID> id { nullptr };
    std::string name;
    std::atomic<int> notified { 0 };
    std::atomic<bool> sawExit { false };
};
} // namespace

TEST ("threads: an event lets one wait through, or every one until reset; a wait times out")
{
    WaitableEvent once;
    once.signal();
    CHECK (once.wait (0));
    CHECK (! once.wait (0));   // reset by the wait

    WaitableEvent held (true);
    held.signal();
    CHECK (held.wait (0) && held.wait (0));
    held.reset();
    CHECK (! held.wait (0));

    const auto t = std::chrono::steady_clock::now();
    CHECK (! once.wait (50));
    CHECK (msSince (t) >= 45);

    std::atomic<bool> through { false };
    Thread::launch ([&] { once.wait(); through = true; });
    Thread::sleep (20);
    CHECK (! through);
    once.signal();
    for (int i = 0; i < 500 && ! through; ++i) Thread::sleep (2);
    CHECK (through);
}

TEST ("threads: a thread starts once, runs with its name, is woken, and stops when asked")
{
    Waiter w;
    CHECK (! w.isThreadRunning());
    CHECK (w.startThread (Thread::Priority::high));
    CHECK (w.isThreadRunning());
    CHECK (! w.startThread());   // already running
    CHECK (w.started.wait (5000));
    CHECK (w.me == &w);
    CHECK (w.id == w.getThreadId() && w.id != Thread::getCurrentThreadId());
   #if defined (__linux__)
    CHECK_EQ (w.name, std::string ("kf test waiter"));   // 14 bytes: within Linux's 15
   #elif defined (__APPLE__)
    CHECK_EQ (w.name, std::string ("kf test waiter"));
   #endif
    w.notify();
    for (int i = 0; i < 500 && w.notified == 0; ++i) Thread::sleep (2);
    CHECK_EQ (w.notified.load(), 1);
    CHECK (w.stopThread (5000));
    CHECK (! w.isThreadRunning());
    CHECK (w.sawExit);
    CHECK (Thread::getCurrentThread() == nullptr);
    CHECK (! Thread::currentThreadShouldExit());
    // And again, after it's finished.
    CHECK (w.startThread());
    CHECK (w.started.wait (5000));
    CHECK (w.stopThread (5000));
}

TEST ("threads: a name longer than Linux takes is cut, at a letter's edge, not refused")
{
    struct Named final : public Thread
    {
        Named() : Thread ("Kalibre: plug-in scan \xc3\xa9t\xc3\xa9") {}
        ~Named() override { stopThread (5000); }
        void run() override
        {
           #if ! defined (_WIN32)
            char n[64] = {};
            pthread_getname_np (pthread_self(), n, sizeof (n));
            name = n;
           #endif
            done.signal();
        }
        std::string name;
        WaitableEvent done;
    } t;
    CHECK (t.startThread());
    CHECK (t.done.wait (5000));
    t.waitForThreadToExit (5000);
   #if defined (__linux__)
    CHECK_EQ (t.name, std::string ("Kalibre: plug-i"));
   #elif defined (__APPLE__)
    CHECK_EQ (t.name, std::string ("Kalibre: plug-in scan \xc3\xa9t\xc3\xa9"));
   #endif
}

TEST ("threads: launch runs a function once on a thread of its own, which goes when done")
{
    std::atomic<int> ran { 0 };
    std::atomic<Thread::ThreadID> where { nullptr };
    WaitableEvent done;
    CHECK (Thread::launch (Thread::Priority::low, [&] { ++ran; where = Thread::getCurrentThreadId(); done.signal(); }));
    CHECK (done.wait (5000));
    CHECK_EQ (ran.load(), 1);
    CHECK (where != Thread::getCurrentThreadId());
}

TEST ("threads: a thread that won't stop is stopped by force once the time is up, as JUCE's is")
{
    struct Stubborn final : public Thread
    {
        Stubborn() : Thread ("kf stubborn") {}
        void run() override { for (;;) Thread::sleep (10); }   // never looks
    } t;
    CHECK (t.startThread());
    Thread::sleep (20);
    const auto start = std::chrono::steady_clock::now();
    CHECK (! t.stopThread (100));
    CHECK (msSince (start) >= 95);
    CHECK (! t.isThreadRunning());
}

#if defined (__linux__)
TEST ("threads: one stopped by force has let go of what it had before stopThread returns (Build 952)")
{
    struct Holder final : public Thread
    {
        Holder() : Thread ("kf holder") {}
        std::atomic<bool> letGo { false };
        void run() override
        {
            struct Held { std::atomic<bool>& done; ~Held() { Thread::sleep (30); done = true; } } held { letGo };
            for (;;) Thread::sleep (10);
        }
    } t;
    CHECK (t.startThread());
    Thread::sleep (20);
    CHECK (! t.stopThread (50));
    CHECK (t.letGo.load());
}
#endif

TEST ("messages: posted from many threads, run on the message thread, each thread's in its order")
{
    messages::becomeMessageThread();
    CHECK (messages::isThisTheMessageThread());
    std::vector<std::pair<int, int>> got;
    std::atomic<int> wrongThread { 0 };
    WaitableEvent go (true);
    std::atomic<int> finished { 0 };
    for (int who = 0; who < 4; ++who)
        Thread::launch ([&, who]
        {
            CHECK (! messages::isThisTheMessageThread());
            go.wait();
            for (int i = 0; i < 500; ++i)
                messages::post ([&, who, i] { if (! messages::isThisTheMessageThread()) ++wrongThread; got.push_back ({ who, i }); });
            ++finished;
        });
    go.signal();
    for (int i = 0; i < 500 && (finished < 4 || got.size() < 2000); ++i) messages::runDispatchLoopUntil (5);
    CHECK_EQ (got.size(), (size_t) 2000);
    CHECK_EQ (wrongThread.load(), 0);
    int next[4] = {};
    bool inOrder = true;
    for (auto [who, i] : got) { inOrder = inOrder && i == next[who]; next[who] = i + 1; }
    CHECK (inOrder);
}

TEST ("timers: each calls back about as often as asked, on the message thread, and stops when told")
{
    struct Counter final : public Timer
    {
        ~Counter() override { stopTimer(); }
        void timerCallback() override { ++count; if (! messages::isThisTheMessageThread()) ++wrongThread; if (stopAfter > 0 && count == stopAfter) stopTimer(); }
        int count = 0, stopAfter = 0, wrongThread = 0;
    } fast, slow, three;
    CHECK (! fast.isTimerRunning() && fast.getTimerInterval() == 0);
    fast.startTimer (10);
    slow.startTimerHz (20);
    CHECK_EQ (slow.getTimerInterval(), 50);
    three.stopAfter = 3;
    three.startTimer (5);
    CHECK (fast.isTimerRunning());
    messages::runDispatchLoopUntil (1000);
    std::printf ("  in a second: every 10 ms %d times, every 50 ms %d, three %d\n", fast.count, slow.count, three.count);
    // How often is the system's to say: a command-line program's 10 ms wait takes about 12 ms
    // on a Mac (84 a second here), and CI's busy Mac gave 25 (Build of 075cc20). kf's timer
    // waits as JUCE's does, and the rate against JUCE's, side by side, is TestOwnThreads.cpp's.
    // Here: again and again, never faster than asked, the faster one more often.
    CHECK (fast.count >= 10 && fast.count <= 101);
    CHECK (slow.count >= 3 && slow.count <= 21);
    CHECK (fast.count > slow.count);
    CHECK_EQ (three.count, 3);
    CHECK (! three.isTimerRunning());
    CHECK_EQ (fast.wrongThread + slow.wrongThread, 0);
    fast.stopTimer();
    CHECK (! fast.isTimerRunning() && fast.getTimerInterval() == 0);
    const int was = fast.count;
    messages::runDispatchLoopUntil (100);
    CHECK_EQ (fast.count, was);
    slow.startTimerHz (0);
    CHECK (! slow.isTimerRunning());
}

TEST ("timers: due at once, they're called soonest first; one can delete itself; callAfterDelay in time order")
{
    std::vector<std::string> order;
    struct Named final : public Timer
    {
        Named (std::vector<std::string>& o, std::string n) : order (o), name (std::move (n)) {}
        ~Named() override { stopTimer(); }
        void timerCallback() override { order.push_back (name); stopTimer(); }
        std::vector<std::string>& order;
        std::string name;
    } c (order, "30"), a (order, "10"), b (order, "20");
    c.startTimer (30);
    a.startTimer (10);
    b.startTimer (20);
    Timer::callAfterDelay (40, [&] { order.push_back ("after 40"); });
    Timer::callAfterDelay (15, [&] { order.push_back ("after 15"); });

    struct Gone final : public Timer
    {
        explicit Gone (bool& d) : done (d) {}
        void timerCallback() override { done = true; delete this; }
        bool& done;
    };
    bool goneDone = false;
    (new Gone (goneDone))->startTimer (5);

    messages::runDispatchLoopUntil (300);
    CHECK_EQ (order, (std::vector<std::string> { "10", "after 15", "20", "30", "after 40" }));
    CHECK (goneDone);
}

TEST ("async updates: asked a thousand times from four threads, handled once; cancelled, not at all")
{
    struct Updater final : public AsyncUpdater
    {
        void handleAsyncUpdate() override { ++handled; }
        int handled = 0;
    } u;
    messages::becomeMessageThread();
    WaitableEvent go (true);
    std::atomic<int> finished { 0 };
    for (int t = 0; t < 4; ++t)
        Thread::launch ([&] { go.wait(); for (int i = 0; i < 250; ++i) u.triggerAsyncUpdate(); ++finished; });
    go.signal();
    while (finished < 4) Thread::sleep (1);
    CHECK (u.isUpdatePending());
    messages::runDispatchLoopUntil (50);
    CHECK_EQ (u.handled, 1);
    CHECK (! u.isUpdatePending());

    u.triggerAsyncUpdate();
    u.cancelPendingUpdate();
    messages::runDispatchLoopUntil (30);
    CHECK_EQ (u.handled, 1);

    u.triggerAsyncUpdate();
    u.handleUpdateNowIfNeeded();
    CHECK_EQ (u.handled, 2);
    messages::runDispatchLoopUntil (30);
    CHECK_EQ (u.handled, 2);   // not again
}

TEST ("change messages: every listener once, in the order added; one removed during the call isn't called; one added isn't")
{
    struct Listener final : public ChangeListener
    {
        Listener (std::vector<int>& o, int n) : order (o), name (n) {}
        void changeListenerCallback (ChangeBroadcaster* b) override
        {
            order.push_back (name);
            if (removeOther != nullptr) b->removeChangeListener (removeOther);
            if (addOther != nullptr) b->addChangeListener (addOther);
        }
        std::vector<int>& order;
        int name;
        ChangeListener* removeOther = nullptr;
        ChangeListener* addOther = nullptr;
    };
    std::vector<int> order;
    ChangeBroadcaster b;
    Listener one (order, 1), two (order, 2), three (order, 3), four (order, 4);
    b.sendChangeMessage();   // no listeners: nothing
    b.addChangeListener (&one);
    b.addChangeListener (&two);
    b.addChangeListener (&two);   // once only
    b.addChangeListener (&three);
    for (int i = 0; i < 10; ++i) b.sendChangeMessage();
    messages::runDispatchLoopUntil (30);
    CHECK_EQ (order, (std::vector<int> { 1, 2, 3 }));

    order.clear();
    one.removeOther = &three;
    one.addOther = &four;
    b.sendSynchronousChangeMessage();
    CHECK_EQ (order, (std::vector<int> { 1, 2 }));
    order.clear();
    one.removeOther = nullptr;
    one.addOther = nullptr;
    two.removeOther = &one;   // already called: the rest go on
    b.sendChangeMessage();
    b.dispatchPendingMessages();
    CHECK_EQ (order, (std::vector<int> { 1, 2, 4 }));
    b.removeAllChangeListeners();
    order.clear();
    b.sendChangeMessage();
    messages::runDispatchLoopUntil (20);
    CHECK (order.empty());
}

TEST ("locks (0199, layer 7, piece 5c): a value set for a scope is put back after, as JUCE's ScopedValueSetter, or to what's asked")
{
    bool busy = false;
    int depth = 3;
    {
        const kf::ScopedValueSetter<bool> b (busy, true);
        CHECK (busy);
        {
            const kf::ScopedValueSetter<int> d (depth, 7);
            CHECK_EQ (depth, 7);
            depth = 9;   // changed inside: still put back to what it was when set
        }
        CHECK_EQ (depth, 3);
        {
            const kf::ScopedValueSetter<int> d (depth, 5, 11);   // put back to 11, not 3
            CHECK_EQ (depth, 5);
        }
        CHECK_EQ (depth, 11);
    }
    CHECK (! busy);
}
