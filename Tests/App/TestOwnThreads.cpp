// kf's threads, messages and timers against JUCE's (decision 0194, layer 4 of stage 3),
// side by side in the same program, on JUCE's message loop (kal::useJuceMessageLoop):
// the same answers to the same calls, the same order of messages, timers as often
// and as on time, the same listeners called.
//
// Since piece 8 of layer 7, each side tells its own story and JUCE's is kept
// (Tests/App/References/threads/, whole), a file per system where the system says what it
// is (a thread's priority and name, a real-time thread's policy); what is the machine's
// own (how often a timer is called, how late) is checked on Kalibre's alone, and beside
// JUCE's while it's here; messages from several threads are kf's alone once JUCE is gone.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Clock.h"
#include "Messages.h"
#include "References.h"
#include "Threads.h"
#include "Weak.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_events/juce_events.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <numeric>
#include <string>
#include <mutex>
#include <thread>
#include <vector>

#if KF_MAC
 #include <pthread/qos.h>
 #include <mach/mach.h>
 #include <mach/thread_policy.h>
#elif KF_LINUX
 #include <pthread.h>
 #include <sched.h>
#elif KF_WINDOWS
 #include <windows.h>
#endif

namespace
{
// The thread's priority as the system sees it, read on the thread itself.
int systemPriority()
{
   #if KF_MAC
    return (int) qos_class_self();
   #elif KF_LINUX
    int policy = 0;
    sched_param p {};
    pthread_getschedparam (pthread_self(), &policy, &p);
    return policy * 1000 + p.sched_priority;
   #elif KF_WINDOWS
    return GetThreadPriority (GetCurrentThread());
   #else
    return 0;
   #endif
}

std::string systemName()
{
   #if KF_MAC || KF_LINUX
    char n[64] = {};
    pthread_getname_np (pthread_self(), n, sizeof (n));
    return n;
   #else
    return {};
   #endif
}

// What a thread of either side saw on itself, and its answers, in one line.
template <typename Base, typename Event>
struct One final : public Base
{
    explicit One (const char* n) : Base (n) {}
    ~One() override { this->stopThread (5000); }
    void run() override
    {
        priority = systemPriority();
        name = systemName();
        id = (void*) Base::getCurrentThreadId();
        kfMessageThread = kf::messages::isThisTheMessageThread();
        shouldExitAtStart = this->threadShouldExit();
        started.signal();
        while (! this->threadShouldExit()) this->wait (-1);
    }
    int priority = 0;
    std::string name;
    void* id = nullptr;
    bool kfMessageThread = true, shouldExitAtStart = true;
    Event started;
};

std::string yes (bool b) { return b ? "yes" : "no"; }

template <typename Base, typename Event, typename Priority>
std::string threadStory (Priority p)
{
    One<Base, Event> t ("Kalibre test");
    std::string line = yes (t.isThreadRunning());
    line += " " + yes (t.startThread (p)) + " " + yes (t.isThreadRunning());
    line += " " + yes (t.startThread (p));   // false: running
    line += " started " + yes (t.started.wait (5000));
    line += " priority " + std::to_string (t.priority) + " named \"" + t.name + "\"";
    line += " own id " + yes (t.id == (void*) t.getThreadId());
    line += " message thread " + yes (t.kfMessageThread) + " stop at start " + yes (t.shouldExitAtStart) + " stop " + yes (t.threadShouldExit());
    line += " stopped " + yes (t.stopThread (5000)) + " " + yes (t.isThreadRunning()) + " " + yes (t.threadShouldExit());   // still told to stop, until started again
    line += " again " + yes (t.stopThread (5000));   // stopping one stopped: true
    return line;
}

template <typename Event>
std::string eventStory()
{
    std::string line;
    for (bool manual : { false, true })
    {
        Event e (manual);
        line += yes (e.wait (0));
        e.signal();
        line += yes (e.wait (0)) + yes (e.wait (0));
        e.reset();
        line += yes (e.wait (5));
        e.signal(); e.signal();
        line += yes (e.wait (0)) + yes (e.wait (0)) + ";";
    }
    return line;
}
} // namespace

TEST ("threads (0194, layer 4): kf::Thread answers as JUCE's Thread does, at every priority, with the system's own priority and name")
{
    const kf::Thread::Priority priorities[] = { kf::Thread::Priority::highest, kf::Thread::Priority::high, kf::Thread::Priority::normal,
                                                kf::Thread::Priority::low, kf::Thread::Priority::background };
    std::vector<std::string> juces, ours;
   #if KALIBRE_TESTS_ASK_JUCE
    const juce::Thread::Priority juceOnes[] = { juce::Thread::Priority::highest, juce::Thread::Priority::high, juce::Thread::Priority::normal,
                                                juce::Thread::Priority::low, juce::Thread::Priority::background };
    for (auto p : juceOnes) juces.push_back (threadStory<juce::Thread, juce::WaitableEvent> (p));
   #endif
    for (auto p : priorities) ours.push_back (threadStory<kf::Thread, kf::WaitableEvent> (p));
    const auto kept = kal::testing::references::juceWordsOnThisSystem ("threads/priorities", juces);
    for (size_t i = 0; i < ours.size(); ++i) std::printf ("  priority %d: %s\n", (int) priorities[i], ours[i].c_str());
    CHECK_EQ (ours, kept);
    CHECK (kf::Thread::getCurrentThread() == nullptr);   // the test's own thread isn't one of kf's
    CHECK (kf::messages::isThisTheMessageThread());
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK ((void*) juce::Thread::getCurrentThreadId() == kf::Thread::getCurrentThreadId());   // the same ids as JUCE's
    CHECK_EQ (juce::MessageManager::existsAndIsCurrentThread(), kf::messages::isThisTheMessageThread());
    {
        One<kf::Thread, kf::WaitableEvent> t ("Kalibre test");
        t.startThread();
        t.started.wait (5000);
        CHECK (t.id == (void*) t.getThreadId());
    }
   #endif
}

TEST ("threads (0194, layer 4): an event waited on, timed out and signalled, as JUCE's")
{
    // A file per system: a wait timed out rests on the system's own clock and waking (Build 909:
    // Linux's JUCE answered otherwise than the Mac's).
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = { eventStory<juce::WaitableEvent>() };
   #endif
    CHECK_EQ (std::vector<std::string> { eventStory<kf::WaitableEvent>() }, kal::testing::references::juceWordsOnThisSystem ("threads/events", juces));
}

TEST ("messages (0194, layer 4): posted by kf and by JUCE from several threads at once, run on JUCE's message thread in the order posted")
{
    // Kalibre's and JUCE's posts mixed while JUCE is here; Kalibre's alone after.
    std::vector<std::pair<int, int>> got;
    std::atomic<int> notOnMessageThread { 0 };
    kf::WaitableEvent go (true);
    std::atomic<int> finished { 0 };
    for (int who = 0; who < 4; ++who)
        kf::Thread::launch ([&, who]
        {
            go.wait (-1);
            for (int i = 0; i < 400; ++i)
            {
                auto f = [&, who, i]
                {
                    if (! kf::messages::isThisTheMessageThread()) ++notOnMessageThread;
                   #if KALIBRE_TESTS_ASK_JUCE
                    if (! juce::MessageManager::existsAndIsCurrentThread()) ++notOnMessageThread;
                   #endif
                    got.push_back ({ who, i });
                };
               #if KALIBRE_TESTS_ASK_JUCE
                if ((i + who) % 2 != 0) { juce::MessageManager::callAsync (f); continue; }
               #endif
                kf::messages::post (f);
            }
            ++finished;
        });
    go.signal();
    for (int i = 0; i < 1000 && (finished < 4 || got.size() < 1600); ++i)
        kf::messages::runDispatchLoopUntil (5);
    CHECK_EQ (got.size(), (size_t) 1600);
    CHECK_EQ (notOnMessageThread.load(), 0);
    int next[4] = {};
    bool inOrder = true;
    for (auto [who, i] : got) { inOrder = inOrder && i == next[who]; next[who] = i + 1; }
    CHECK (inOrder);   // kf's and JUCE's interleaved exactly as each thread posted them
}

namespace
{
template <typename Base>
struct Ticker final : public Base
{
    ~Ticker() override { this->stopTimer(); }
    void timerCallback() override
    {
        const auto now = kf::time::msCounterHiRes();
        if (last > 0) gaps.push_back (now - last);
        last = now;
        ++count;
        if (! kf::messages::isThisTheMessageThread()) ++offThread;
        if (block > 0) { kf::Thread::sleep (block); block = 0; }
    }
    double last = 0;
    std::vector<double> gaps;
    int count = 0, offThread = 0, block = 0;
};

// The system's own waiting, as the yardstick for Kalibre's timers (0199 layer 7, piece 9): a
// thread of its own waiting the interval again and again, nothing of Kalibre's in it. A
// timer can be no more on time than the system wakes a waiting thread: CI's Mac woke it
// late (a 10 ms timer every 12.4 ms, JUCE's as Kalibre's, Builds 909 to 911).
struct Waiting
{
    explicit Waiting (int ms) : thread ([this, ms]
    {
        std::unique_lock<std::mutex> lock (mutex);
        auto last = std::chrono::steady_clock::now();
        bool first = true;
        while (! stop)
        {
            wake.wait_for (lock, std::chrono::milliseconds (ms));
            if (stop) break;
            const auto now = std::chrono::steady_clock::now();
            if (! first) gaps.push_back (std::chrono::duration<double, std::milli> (now - last).count());
            first = false;
            last = now;
            ++count;
        }
    }) {}
    ~Waiting() { finish(); }
    void finish()
    {
        { std::lock_guard<std::mutex> lock (mutex); stop = true; }
        wake.notify_all();
        if (thread.joinable()) thread.join();
    }
    std::mutex mutex;
    std::condition_variable wake;
    bool stop = false;
    std::vector<double> gaps;
    int count = 0;
    std::thread thread;
};

double median (std::vector<double> v)
{
    if (v.empty()) return 0;
    std::sort (v.begin(), v.end());
    return v[v.size() / 2];
}
} // namespace

TEST ("timers (0194, layer 4): kf's timers, beside JUCE's, are called as often and as on time, at every rate Kalibre uses")
{
    // How often is the machine's own: Kalibre's checked against the rate asked for, and
    // beside JUCE's while it's here. A 1 ms timer is as often as the system's timer
    // thread can be: at least half as often as asked.
    const int intervals[] = { 1, 10, 16, 33, 40, 100, 250 };
   #if KALIBRE_TESTS_ASK_JUCE
    std::vector<std::unique_ptr<Ticker<juce::Timer>>> js;
   #endif
    std::vector<std::unique_ptr<Ticker<kf::Timer>>> ks;
    for (int ms : intervals)
    {
        ks.push_back (std::make_unique<Ticker<kf::Timer>>());
        ks.back()->startTimer (ms);
        CHECK_EQ (ks.back()->getTimerInterval(), ms);
        CHECK (ks.back()->isTimerRunning());
       #if KALIBRE_TESTS_ASK_JUCE
        js.push_back (std::make_unique<Ticker<juce::Timer>>());
        js.back()->startTimer (ms);
        CHECK_EQ (js.back()->getTimerInterval(), ks.back()->getTimerInterval());
        CHECK_EQ (js.back()->isTimerRunning(), ks.back()->isTimerRunning());
       #endif
    }
    std::vector<std::unique_ptr<Waiting>> waits;
    for (int ms : intervals) waits.push_back (std::make_unique<Waiting> (ms));
    kf::messages::runDispatchLoopUntil (3000);
    for (auto& w : waits) w->finish();
    for (size_t i = 0; i < std::size (intervals); ++i)
    {
        const auto& k = *ks[i];
        const auto& w = *waits[i];
        const int asked = 3000 / intervals[i];
        const auto onTime = [&] (double gap, int times)   // not "near": a word Windows' headers take (Build 912)
        {
            return intervals[i] == 1 ? times >= asked / 2 : std::abs (times - asked) <= std::max (3, asked / 8) && std::abs (gap - intervals[i]) <= std::max (2.0, intervals[i] * 0.1);
        };
        std::printf ("  every %3d ms, for 3 s: Kalibre's %4d times (median gap %.1f ms), the system's own wait %4d (%.1f ms)",
                     intervals[i], k.count, median (k.gaps), w.count, median (w.gaps));
        // Held to the rate asked where the system keeps time; where it wakes a waiting thread
        // late, as late as that and no later.
        if (onTime (median (w.gaps), w.count))
        {
            CHECK (onTime (median (k.gaps), k.count));
            CHECK (k.count <= asked + 3);
        }
        else if (intervals[i] == 1) CHECK (k.count >= w.count / 2);
        else
        {
            CHECK (k.count >= w.count - std::max (3, w.count / 8));
            CHECK (median (k.gaps) <= median (w.gaps) + std::max (2.0, intervals[i] * 0.1));
        }
        CHECK_EQ (k.offThread, 0);
       #if KALIBRE_TESTS_ASK_JUCE
        const auto& j = *js[i];
        std::printf (", JUCE's %4d (%.1f ms)", j.count, median (j.gaps));
        CHECK (std::abs (j.count - k.count) <= std::max (3, j.count / 8));
        CHECK (std::abs (median (j.gaps) - median (k.gaps)) <= std::max (2.0, intervals[i] * 0.1));
       #endif
        std::printf ("\n");
    }
    // Stopped, as JUCE's: nothing more.
    for (auto& k : ks) k->stopTimer();
   #if KALIBRE_TESTS_ASK_JUCE
    for (auto& j : js) j->stopTimer();
   #endif
    CHECK (! ks[0]->isTimerRunning());
    const int was = ks[1]->count;
    kf::messages::runDispatchLoopUntil (100);
    CHECK_EQ (ks[1]->count, was);
}

TEST ("timers (0194, layer 4): after the message thread is held up, kf's catch up as JUCE's do: once, not in a burst")
{
    Ticker<kf::Timer> k, holder;
    k.startTimer (10);
   #if KALIBRE_TESTS_ASK_JUCE
    Ticker<juce::Timer> j;
    j.startTimer (10);
   #endif
    kf::messages::runDispatchLoopUntil (200);
    // One callback holds the message thread for 300 ms, as a slow dialog might.
    holder.block = 300;
    holder.startTimer (1);
    kf::messages::runDispatchLoopUntil (20);
    holder.stopTimer();
    const int kBefore = k.count;
   #if KALIBRE_TESTS_ASK_JUCE
    const int jBefore = j.count;
   #endif
    kf::messages::runDispatchLoopUntil (40);
    std::printf ("  in the 40 ms after: Kalibre's %d\n", k.count - kBefore);
    CHECK (k.count - kBefore <= 6);
    CHECK (k.count - kBefore >= 1);   // caught up: called again, once at least
   #if KALIBRE_TESTS_ASK_JUCE
    std::printf ("  JUCE's %d\n", j.count - jBefore);
    CHECK (std::abs ((j.count - jBefore) - (k.count - kBefore)) <= 2);
   #endif
}

TEST ("timers (0194, layer 4): when the message thread was held up past several timers, the most overdue comes first, as JUCE's")
{
    // CI's busy Mac held Kalibre's message thread long enough that a timer
    // due at 10 ms and one due at 150 ms were both late, and Kalibre's
    // called them the other way round from JUCE's.
    auto script = [] (auto& late, auto& early, auto& again, std::vector<std::string>& log)
    {
        late.startTimer (150);
        early.startTimer (10);
        again.startTimer (60);
        kf::Thread::sleep (250);   // the message thread held up
        kf::messages::runDispatchLoopUntil (100);
        late.stopTimer(); early.stopTimer(); again.stopTimer();
        log.push_back ("end");
    };
    struct K final : public kf::Timer { std::vector<std::string>* log; std::string name; void timerCallback() override { log->push_back (name); stopTimer(); } };
    std::vector<std::string> kl;
    K k1, k2, k3;
    k1.log = k2.log = k3.log = &kl;
    k1.name = "150"; k2.name = "10"; k3.name = "60";
    script (k1, k2, k3, kl);
    CHECK_EQ (kl, (std::vector<std::string> { "10", "60", "150", "end" }));   // JUCE's order
   #if KALIBRE_TESTS_ASK_JUCE
    struct J final : public juce::Timer { std::vector<std::string>* log; std::string name; void timerCallback() override { log->push_back (name); stopTimer(); } };
    std::vector<std::string> jl;
    J j1, j2, j3;
    j1.log = j2.log = j3.log = &jl;
    j1.name = "150"; j2.name = "10"; j3.name = "60";
    script (j1, j2, j3, jl);
    CHECK_EQ (jl, kl);
   #endif
}

TEST ("timers (0194, layer 4): started from another thread, stopped and restarted in a callback, callAfterDelay in order, as JUCE's")
{
    auto script = [] (auto& timerA, auto& timerB, auto callAfterDelay, std::vector<std::string>& log)
    {
        kf::WaitableEvent started;
        // Spaced 70 ms and more apart: CI's busy Mac ran JUCE's own late enough
        // to swap events 5 ms apart (Build of 7059ad9), so the order checked is
        // the timers', not the machine's.
        kf::Thread::launch ([&] { timerA.startTimer (150); started.signal(); });
        started.wait (5000);
        timerB.startTimer (5);
        callAfterDelay (220, [&log] { log.push_back ("after 220"); });
        callAfterDelay (500, [&log] { log.push_back ("after 500"); });
        kf::messages::runDispatchLoopUntil (700);
    };
   #if KALIBRE_TESTS_ASK_JUCE
    struct JA final : public juce::Timer { std::vector<std::string>* log; void timerCallback() override { log->push_back ("A"); stopTimer(); } };
    struct JB final : public juce::Timer { std::vector<std::string>* log; int n = 0;
        void timerCallback() override { log->push_back ("B"); if (++n == 2) startTimer (300); if (n == 3) stopTimer(); } };
   #endif
    struct KA final : public kf::Timer { std::vector<std::string>* log; void timerCallback() override { log->push_back ("A"); stopTimer(); } };
    struct KB final : public kf::Timer { std::vector<std::string>* log; int n = 0;
        void timerCallback() override { log->push_back ("B"); if (++n == 2) startTimer (300); if (n == 3) stopTimer(); } };
    // CI's busy Mac has also held the message thread up for 150 ms and more
    // in one half or the other (JUCE's, Build of d4efd5f; Kalibre's, of
    // 1406cce), which reorders any timers: so each side gets three tries
    // to show its order undisturbed, and both must.
    const std::vector<std::string> expected { "B", "B", "A", "after 220", "B", "after 500" };
    std::vector<std::string> jl, kl;
   #if KALIBRE_TESTS_ASK_JUCE
    for (int attempt = 0; attempt < 3 && jl != expected; ++attempt)
    {
        jl.clear();
        JA ja; JB jb;
        ja.log = jb.log = &jl;
        script (ja, jb, [] (int ms, std::function<void()> f) { juce::Timer::callAfterDelay (ms, std::move (f)); }, jl);
        kf::messages::runDispatchLoopUntil (50);
    }
   #endif
    for (int attempt = 0; attempt < 3 && kl != expected; ++attempt)
    {
        kl.clear();
        KA ka; KB kb;
        ka.log = kb.log = &kl;
        script (ka, kb, [] (int ms, std::function<void()> f) { kf::Timer::callAfterDelay (ms, std::move (f)); }, kl);
        kf::messages::runDispatchLoopUntil (50);
    }
    // JUCE's own held up all three times (CI's Mac, Build of bb5a95b: A
    // first) says the machine was busy, not that Kalibre's differ: the order
    // JUCE's keeps undisturbed is what Kalibre's must keep.
   #if KALIBRE_TESTS_ASK_JUCE
    if (jl == expected)
        CHECK_EQ (jl, kl);
    else
        std::printf ("    JUCE's own timers were held up three times running, so only Kalibre's order is checked\n");
   #endif
    CHECK_EQ (kl, expected);   // JUCE's order
}

namespace
{
// An async update among posted messages, on either side: it comes where it was first asked
// for, once; cancelled, nothing; handled now, at once.
template <typename Updater, typename Post>
std::vector<std::string> updateStory (Post post)
{
    std::vector<std::string> log;
    struct U final : public Updater { std::vector<std::string>* log; void handleAsyncUpdate() override { log->push_back ("update"); } } u;
    u.log = &log;
    post ([&] { log.push_back ("1"); });
    u.triggerAsyncUpdate();
    post ([&] { log.push_back ("2"); });
    u.triggerAsyncUpdate();
    post ([&] { log.push_back ("3"); });
    kf::messages::runDispatchLoopUntil (50);
    log.push_back (u.isUpdatePending() ? "pending" : "none pending");
    u.triggerAsyncUpdate();
    u.cancelPendingUpdate();
    log.push_back (u.isUpdatePending() ? "pending" : "none pending");
    u.triggerAsyncUpdate();
    u.handleUpdateNowIfNeeded();
    log.push_back ("now");
    kf::messages::runDispatchLoopUntil (50);
    return log;
}
} // namespace

TEST ("messages (0194, layer 4): an async update comes where it was first asked for among the messages, once, as JUCE's")
{
    const auto ours = updateStory<kf::AsyncUpdater> ([] (std::function<void()> f) { kf::messages::post (std::move (f)); });
    // JUCE's story, written out.
    CHECK_EQ (ours, (std::vector<std::string> { "1", "update", "2", "3", "none pending", "none pending", "update", "now" }));
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK_EQ (updateStory<juce::AsyncUpdater> ([] (std::function<void()> f) { juce::MessageManager::callAsync (std::move (f)); }), ours);
    // Kalibre's and JUCE's mixed: each where it was asked for among both's messages.
    std::vector<std::string> log;
    struct JU final : public juce::AsyncUpdater { std::vector<std::string>* log; void handleAsyncUpdate() override { log->push_back ("juce update"); } } ju;
    struct KU final : public kf::AsyncUpdater { std::vector<std::string>* log; void handleAsyncUpdate() override { log->push_back ("kf update"); } } ku;
    ju.log = ku.log = &log;
    juce::MessageManager::callAsync ([&] { log.push_back ("1"); });
    ku.triggerAsyncUpdate();
    ju.triggerAsyncUpdate();
    kf::messages::post ([&] { log.push_back ("2"); });
    ku.triggerAsyncUpdate();
    ju.triggerAsyncUpdate();
    juce::MessageManager::callAsync ([&] { log.push_back ("3"); });
    kf::messages::runDispatchLoopUntil (50);
    CHECK_EQ (log, (std::vector<std::string> { "1", "kf update", "juce update", "2", "3" }));
   #endif
}

namespace
{
#if KALIBRE_TESTS_ASK_JUCE
struct JL final : public juce::ChangeListener
{
    std::vector<int>* order = nullptr; int name = 0;
    juce::ChangeListener* removeOther = nullptr; juce::ChangeListener* addOther = nullptr;
    void changeListenerCallback (juce::ChangeBroadcaster* b) override
    {
        order->push_back (name);
        if (removeOther != nullptr) b->removeChangeListener (removeOther);
        if (addOther != nullptr) b->addChangeListener (addOther);
    }
};
#endif

struct KL final : public kf::ChangeListener
{
    std::vector<int>* order = nullptr; int name = 0;
    kf::ChangeListener* removeOther = nullptr; kf::ChangeListener* addOther = nullptr;
    void changeListenerCallback (kf::ChangeBroadcaster* b) override
    {
        order->push_back (name);
        if (removeOther != nullptr) b->removeChangeListener (removeOther);
        if (addOther != nullptr) b->addChangeListener (addOther);
    }
};

// Five listeners, each step a change made during the call: removing ones before and
// after, adding, clearing, sent several times, synchronously and not.
template <typename B, typename L>
std::vector<int> runChanges()
{
    std::vector<int> order;
    B b;
    L l[5];
    for (int i = 0; i < 5; ++i) { l[i].order = &order; l[i].name = i + 1; }
    auto pump = [] { kf::messages::runDispatchLoopUntil (20); };
    b.sendChangeMessage(); pump();
    for (int i = 0; i < 4; ++i) b.addChangeListener (&l[i]);
    b.addChangeListener (&l[1]);
    for (int i = 0; i < 5; ++i) b.sendChangeMessage();
    pump(); order.push_back (0);
    l[0].removeOther = &l[2]; l[0].addOther = &l[4];
    b.sendSynchronousChangeMessage(); order.push_back (0);
    l[0].removeOther = l[0].addOther = nullptr;
    l[1].removeOther = &l[0];
    b.sendChangeMessage(); b.dispatchPendingMessages(); order.push_back (0);
    l[1].removeOther = &l[1];   // itself
    b.sendChangeMessage(); pump(); order.push_back (0);
    b.sendChangeMessage(); pump(); order.push_back (0);
    b.removeAllChangeListeners();
    b.sendChangeMessage(); pump();
    return order;
}
} // namespace

TEST ("messages (0194, layer 4): change messages reach the same listeners in the same order as JUCE's, through adds and removes during the call")
{
    namespace refs = kal::testing::references;
    auto words = [] (const std::vector<int>& order) { std::string s; for (auto n : order) s += std::to_string (n) + " "; return std::vector<std::string> { s }; };
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepText ("threads/changes.txt", refs::joined (words (runChanges<juce::ChangeBroadcaster, JL>())));
   #endif
    const auto k = runChanges<kf::ChangeBroadcaster, KL>();
    CHECK_EQ (refs::differingWords ("threads/changes.txt", words (k)), 0);
    CHECK (! k.empty());
}

// One scenario, run on JUCE's pool and on Kalibre's: what ran, in what order, what was
// dropped, how the waits answered. `Pool` gives the two the same calls.
namespace
{
struct PoolStory
{
    std::vector<int> ran;
    bool timedOutWhileRunning = true, waitedForRunning = false, sawStop = false;
    int jobsAfterDrop = -1;
    bool operator== (const PoolStory&) const = default;
};

template <typename Pool, typename ShouldExit>
PoolStory poolStory (ShouldExit shouldExit)
{
    PoolStory story;
    std::mutex m;
    auto note = [&] (int i) { const std::lock_guard<std::mutex> l (m); story.ran.push_back (i); };
    {
        Pool pool (1);
        // One thread: they run in the order given.
        for (int i = 0; i < 20; ++i) pool.addJob ([&, i] { note (i); });
        while (pool.getNumJobs() > 0) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        // A long job running, three waiting: dropping them leaves the running one,
        // and a short wait says it's still running.
        std::atomic<bool> started { false }, release { false };
        pool.addJob ([&] { started = true; while (! release) std::this_thread::sleep_for (std::chrono::milliseconds (1)); note (100); });
        for (int i = 0; i < 3; ++i) pool.addJob ([&, i] { note (200 + i); });
        while (! started) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        story.timedOutWhileRunning = pool.removeAllJobs (false, 50);
        story.jobsAfterDrop = pool.getNumJobs();
        release = true;
        story.waitedForRunning = pool.removeAllJobs (false, 5000);
        // A job told to stop, as Kalibre's previews and warps are when they go.
        std::atomic<bool> running { false };
        pool.addJob ([&] { running = true; for (int i = 0; i < 5000 && ! shouldExit(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (1));
                           story.sawStop = shouldExit(); });
        while (! running) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        pool.removeAllJobs (true, 5000);
        // Jobs left waiting when it goes are dropped, not run.
        pool.addJob ([&] { std::this_thread::sleep_for (std::chrono::milliseconds (30)); note (300); });
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
        for (int i = 0; i < 3; ++i) pool.addJob ([&, i] { note (400 + i); });
    }
    return story;
}
} // namespace

namespace
{
// One telling of the message thread held, with JUCE's lock or Kalibre's: each step
// noted, in the order it happened.
template <typename Lock, typename Holds>
std::vector<std::string> lockStory (Holds holds)
{
    std::mutex m;
    std::vector<std::string> log;
    auto note = [&] (std::string s) { const std::scoped_lock l (m); log.push_back (std::move (s)); };
    auto yes = [] (bool b) { return std::string (b ? " yes" : " no"); };
    auto pumpUntil = [] (kf::WaitableEvent& e) { for (int i = 0; i < 400 && ! e.wait (0); ++i) kf::messages::runDispatchLoopUntil (5); };

    // On the message thread: held at once, twice over.
    {
        Lock a;
        Lock b;
        note ("message thread holds" + yes (a.lockWasGained() && b.lockWasGained()) + yes (holds()));
    }
    note ("message thread after" + yes (holds()));

    // A thread asks while a message waits: the message runs first, then the thread
    // holds (and again, nested); what's posted while it holds runs once it lets go.
    kf::WaitableEvent asked, done;
    kf::messages::post ([&] { note ("1"); });
    std::thread t ([&]
    {
        note ("thread before" + yes (holds()));
        asked.signal();
        {
            Lock lock;
            note ("thread holds" + yes (lock.lockWasGained()) + yes (holds()));
            {
                Lock inner;
                note ("nested" + yes (inner.lockWasGained()) + yes (holds()));
            }
            note ("still holds" + yes (holds()));
            kf::messages::post ([&] { note ("2"); });
            kf::Thread::sleep (40);
            note ("letting go");
        }
        done.signal();
    });
    asked.wait (-1);
    pumpUntil (done);
    t.join();
    kf::messages::runDispatchLoopUntil (30);

    // Two threads: the second asks while the first holds, and holds once it lets go.
    kf::WaitableEvent aHolds, bAsked, aDone, bDone;
    std::thread a ([&]
    {
        {
            Lock lock;
            note ("A holds" + yes (holds()));
            aHolds.signal();
            bAsked.wait (-1);
            kf::Thread::sleep (20);
            note ("A lets go");
        }
        note ("A after" + yes (holds()));
        aDone.signal();
    });
    std::thread b ([&]
    {
        aHolds.wait (-1);
        note ("B asks" + yes (holds()));
        bAsked.signal();
        {
            Lock lock;
            aDone.wait (-1);
            note ("B holds" + yes (holds()));
        }
        bDone.signal();
    });
    pumpUntil (bDone);
    a.join();
    b.join();
    return log;
}
} // namespace

TEST ("messages (0199, layer 7, piece 5c): Kalibre's own lock of the message thread holds it as JUCE's MessageManagerLock does: at once on it, after what's queued from another thread, nested, and in turns")
{
    const auto own = lockStory<kf::messages::MessageThreadLock> ([] { return kf::messages::currentThreadHoldsMessageThread(); });
   #if KALIBRE_TESTS_ASK_JUCE
    const auto juce = lockStory<juce::MessageManagerLock> ([] { return juce::MessageManager::getInstance()->currentThreadHasLockedMessageManager(); });
    CHECK_EQ (own, juce);
   #endif
    // What JUCE's does, written out.
    CHECK_EQ (own, (std::vector<std::string> { "message thread holds yes yes", "message thread after yes", "thread before no", "1",
                                                "thread holds yes yes", "nested yes yes", "still holds yes", "letting go", "2",
                                                "A holds yes", "B asks no", "A lets go", "A after no", "B holds yes" }));
}

TEST ("threads (0199, layer 6): Kalibre's own thread pool runs, drops and waits for jobs as JUCE's ThreadPool does")
{
    namespace refs = kal::testing::references;
    const auto ours = poolStory<kf::ThreadPool> ([] { return kf::ThreadPool::currentJobShouldExit(); });
    auto show = [] (const char* who, const PoolStory& s)
    {
        std::printf ("    %s: %d ran (last %d), timed out %d, %d left, waited %d, saw stop %d\n", who, (int) s.ran.size(),
                     s.ran.empty() ? -1 : s.ran.back(), (int) s.timedOutWhileRunning, s.jobsAfterDrop, (int) s.waitedForRunning, (int) s.sawStop);
    };
    auto words = [] (const PoolStory& s)
    {
        std::string w;
        for (auto n : s.ran) w += std::to_string (n) + " ";
        return std::vector<std::string> { w + "| timed out " + std::to_string ((int) s.timedOutWhileRunning) + ", " + std::to_string (s.jobsAfterDrop)
                                          + " left, waited " + std::to_string ((int) s.waitedForRunning) + ", saw stop " + std::to_string ((int) s.sawStop) };
    };
   #if KALIBRE_TESTS_ASK_JUCE
    const auto juces = poolStory<juce::ThreadPool> ([] { auto* j = juce::ThreadPoolJob::getCurrentThreadPoolJob(); return j != nullptr && j->shouldExit(); });
    show ("JUCE's", juces);
    refs::keepText ("threads/pool.txt", refs::joined (words (juces)));
   #endif
    show ("Kalibre's", ours);
    CHECK_EQ (refs::differingWords ("threads/pool.txt", words (ours)), 0);
    std::vector<int> expected (20);
    std::iota (expected.begin(), expected.end(), 0);
    expected.push_back (100);
    expected.push_back (300);
    CHECK (ours.ran == expected);
}

namespace
{
struct OursWeak { int n = 1; KF_DECLARE_WEAK_REFERENCEABLE (OursWeak) };
#if KALIBRE_TESTS_ASK_JUCE
struct JucesWeak { int n = 1; JUCE_DECLARE_WEAK_REFERENCEABLE (JucesWeak) };
#endif

// What a message would find: the object while it's there, nothing once it's gone
// or its master is cleared, copies alike, a reference made after clearing empty.
template <template <typename> class Ref, typename Object>
std::vector<int> weakStory()
{
    std::vector<int> seen;
    auto look = [&] (const Ref<Object>& r) { seen.push_back (r.get() != nullptr ? r.get()->n : 0); };
    Ref<Object> none;
    look (none);
    auto* a = new Object();
    Ref<Object> r (a), copy = r;
    look (r); look (copy);
    a->n = 7;
    look (copy);
    delete a;
    look (r); look (copy);
    seen.push_back (r.wasObjectDeleted() ? 1 : 0);
    seen.push_back (none.wasObjectDeleted() ? 1 : 0);
    Object b;
    Ref<Object> beforeClear (&b);
    look (beforeClear);
    b.masterReference.clear();
    look (beforeClear);
    seen.push_back (b.masterReference.getNumActiveWeakReferences());
    return seen;
}
} // namespace

TEST ("threads (0199, layer 6): Kalibre's own weak reference finds its object while it's there and nothing after, as JUCE's; one made on another thread is safe")
{
    namespace refs = kal::testing::references;
    auto words = [] (const std::vector<int>& seen) { std::string s; for (auto n : seen) s += std::to_string (n) + " "; return std::vector<std::string> { s }; };
    const auto ours = weakStory<kf::WeakReference, OursWeak>();
    std::printf ("    Kalibre's: %s\n", words (ours)[0].c_str());
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepText ("threads/weak.txt", refs::joined (words (weakStory<juce::WeakReference, JucesWeak>())));
   #endif
    CHECK_EQ (refs::differingWords ("threads/weak.txt", words (ours)), 0);

    // Made from many threads at once, as a CLAP plug-in's audio thread may ask for a callback.
    auto* object = new OursWeak();
    std::vector<std::thread> threads;
    std::atomic<int> found { 0 };
    for (int t = 0; t < 8; ++t)
        threads.emplace_back ([&] { for (int i = 0; i < 10'000; ++i) found += kf::WeakReference<OursWeak> (object).get() == object ? 1 : 0; });
    for (auto& t : threads) t.join();
    CHECK_EQ (found.load(), 80'000);
    kf::WeakReference<OursWeak> kept (object);
    delete object;
    CHECK (kept.get() == nullptr);
}

namespace
{
// What the system says of a real-time thread, read on it: on the Mac its time
// constraints and quality of service, on Linux its scheduler and priority, on
// Windows its priority and the program's.
std::vector<long long> realtimeSeen()
{
    std::vector<long long> seen { systemPriority() };
   #if KF_MAC
    thread_time_constraint_policy_data_t policy {};
    mach_msg_type_number_t count = THREAD_TIME_CONSTRAINT_POLICY_COUNT;
    boolean_t isDefault = false;
    thread_policy_get (pthread_mach_thread_np (pthread_self()), THREAD_TIME_CONSTRAINT_POLICY, (thread_policy_t) &policy, &count, &isDefault);
    seen.insert (seen.end(), { (long long) isDefault, (long long) policy.period, (long long) policy.computation,
                               (long long) policy.constraint, (long long) policy.preemptible });
   #elif KF_WINDOWS
    seen.push_back ((long long) GetPriorityClass (GetCurrentProcess()));
   #endif
    return seen;
}

template <typename Base, typename Options>
std::vector<long long> startRealtime (const Options& options)
{
    struct T final : Base
    {
        T() : Base ("Kalibre realtime test") {}
        ~T() override { this->stopThread (-1); }
        void run() override { seen = realtimeSeen(); done.signal(); }
        std::vector<long long> seen;
        kf::WaitableEvent done;
    } t;
    const bool started = t.startRealtimeThread (options);
    if (started) t.done.wait (5000);
    t.stopThread (-1);
    auto result = t.seen;
    result.insert (result.begin(), started ? 1 : 0);
    return result;
}
} // namespace

TEST ("threads (0199, layer 6): a real-time thread of Kalibre's own is what JUCE's is to the system, with each set of options (the graph's audio workers' among them)")
{
    using KO = kf::Thread::RealtimeOptions;
    const std::vector<KO> cases {
        KO().withPriority (10),   // the graph's workers
        KO(),
        KO().withPriority (3).withPeriodMs (2.9).withMaximumProcessingTimeMs (2.0),
        KO().withApproximateAudioProcessingTime (512, 48000),
        KO().withProcessingTimeMs (60.0).withMaximumProcessingTimeMs (80.0),
    };
    auto words = [] (const std::vector<long long>& seen) { std::string s; for (auto v : seen) s += std::to_string (v) + " "; return s; };
    std::vector<std::string> ours, juces;
    for (const auto& k : cases) ours.push_back (words (startRealtime<kf::Thread> (k)));
   #if KALIBRE_TESTS_ASK_JUCE
    using JO = juce::Thread::RealtimeOptions;
    const std::vector<JO> juceCases {
        JO().withPriority (10),
        JO(),
        JO().withPriority (3).withPeriodMs (2.9).withMaximumProcessingTimeMs (2.0),
        JO().withApproximateAudioProcessingTime (512, 48000),
        JO().withProcessingTimeMs (60.0).withMaximumProcessingTimeMs (80.0),
    };
    for (const auto& j : juceCases) juces.push_back (words (startRealtime<juce::Thread> (j)));
   #endif
    const auto kept = kal::testing::references::juceWordsOnThisSystem ("threads/realtime", juces);
    int differ = 0;
    for (size_t i = 0; i < ours.size(); ++i)
    {
        const bool same = i < kept.size() && kept[i] == ours[i];
        std::printf ("    %s%s\n", ours[i].c_str(), same ? "" : "(JUCE's differs)");
        differ += same ? 0 : 1;
    }
    CHECK_EQ (differ, 0);
    CHECK_EQ (kept.size(), ours.size());
}
