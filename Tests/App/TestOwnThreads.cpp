// kf's threads, messages and timers against JUCE's (decision 0194, layer 4 of stage 3),
// side by side in the same program, on JUCE's message loop (kal::useJuceMessageLoop):
// the same answers to the same calls, the same order of messages, timers as often
// and as on time, the same listeners called.
#include "Check.h"
#include "Messages.h"

#include <juce_events/juce_events.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <numeric>
#include <string>
#include <vector>

#if JUCE_MAC
 #include <pthread/qos.h>
#elif JUCE_LINUX
 #include <pthread.h>
 #include <sched.h>
#elif JUCE_WINDOWS
 #include <windows.h>
#endif

namespace
{
// The thread's priority as the system sees it, read on the thread itself.
int systemPriority()
{
   #if JUCE_MAC
    return (int) qos_class_self();
   #elif JUCE_LINUX
    int policy = 0;
    sched_param p {};
    pthread_getschedparam (pthread_self(), &policy, &p);
    return policy * 1000 + p.sched_priority;
   #elif JUCE_WINDOWS
    return GetThreadPriority (GetCurrentThread());
   #else
    return 0;
   #endif
}

std::string systemName()
{
   #if JUCE_MAC || JUCE_LINUX
    char n[64] = {};
    pthread_getname_np (pthread_self(), n, sizeof (n));
    return n;
   #else
    return {};
   #endif
}

struct Seen
{
    int priority = 0;
    std::string name;
    void* id = nullptr;
    void* idAsJuce = nullptr;
    bool messageThread = true, kfMessageThread = true;
    bool shouldExitAtStart = true;
};

struct JuceOne final : public juce::Thread
{
    explicit JuceOne (const juce::String& n) : juce::Thread (n) {}
    ~JuceOne() override { stopThread (5000); }
    void run() override
    {
        seen = { systemPriority(), systemName(), (void*) getCurrentThreadId(), (void*) getCurrentThreadId(),
                 juce::MessageManager::existsAndIsCurrentThread(), kf::messages::isThisTheMessageThread(), threadShouldExit() };
        started.signal();
        while (! threadShouldExit()) wait (-1);
    }
    Seen seen;
    juce::WaitableEvent started;
};

struct KfOne final : public kf::Thread
{
    explicit KfOne (const kf::String& n) : kf::Thread (n) {}
    ~KfOne() override { stopThread (5000); }
    void run() override
    {
        seen = { systemPriority(), systemName(), getCurrentThreadId(), (void*) juce::Thread::getCurrentThreadId(),
                 juce::MessageManager::existsAndIsCurrentThread(), kf::messages::isThisTheMessageThread(), threadShouldExit() };
        started.signal();
        while (! threadShouldExit()) wait (-1);
    }
    Seen seen;
    kf::WaitableEvent started;
};
} // namespace

TEST ("threads (0194, layer 4): kf::Thread answers as JUCE's Thread does, at every priority, with the system's own priority and name")
{
    const std::pair<juce::Thread::Priority, kf::Thread::Priority> priorities[] = {
        { juce::Thread::Priority::highest, kf::Thread::Priority::highest },
        { juce::Thread::Priority::high, kf::Thread::Priority::high },
        { juce::Thread::Priority::normal, kf::Thread::Priority::normal },
        { juce::Thread::Priority::low, kf::Thread::Priority::low },
        { juce::Thread::Priority::background, kf::Thread::Priority::background },
    };
    for (auto [jp, kp] : priorities)
    {
        JuceOne j ("Kalibre test");
        KfOne k ("Kalibre test");
        CHECK_EQ (j.isThreadRunning(), k.isThreadRunning());
        CHECK_EQ (j.startThread (jp), k.startThread (kp));
        CHECK_EQ (j.isThreadRunning(), k.isThreadRunning());
        CHECK_EQ (j.startThread (jp), k.startThread (kp));   // both false: running
        CHECK (j.started.wait (5000) && k.started.wait (5000));
        std::printf ("  priority %d: JUCE's thread %d, Kalibre's %d; named \"%s\" and \"%s\"\n", (int) jp,
                     j.seen.priority, k.seen.priority, j.seen.name.c_str(), k.seen.name.c_str());
        CHECK_EQ (j.seen.priority, k.seen.priority);
        CHECK_EQ (j.seen.name, k.seen.name);
        CHECK (k.seen.id == k.seen.idAsJuce);                 // the same thread id JUCE gives
        CHECK (k.seen.id == k.getThreadId());
        CHECK (j.seen.id == (void*) j.getThreadId());
        CHECK_EQ (j.seen.messageThread, k.seen.messageThread);   // false: not the message thread
        CHECK_EQ (j.seen.kfMessageThread, k.seen.kfMessageThread);
        CHECK_EQ (j.seen.shouldExitAtStart, k.seen.shouldExitAtStart);
        CHECK_EQ (j.threadShouldExit(), k.threadShouldExit());
        CHECK_EQ (j.stopThread (5000), k.stopThread (5000));
        CHECK_EQ (j.isThreadRunning(), k.isThreadRunning());
        CHECK_EQ (j.threadShouldExit(), k.threadShouldExit());   // both still true, until started again
        CHECK_EQ (j.stopThread (5000), k.stopThread (5000));   // stopping one stopped: true
    }
    CHECK_EQ (juce::Thread::getCurrentThread() == nullptr, kf::Thread::getCurrentThread() == nullptr);
    CHECK ((void*) juce::Thread::getCurrentThreadId() == kf::Thread::getCurrentThreadId());
    CHECK_EQ (juce::MessageManager::existsAndIsCurrentThread(), kf::messages::isThisTheMessageThread());
}

TEST ("threads (0194, layer 4): an event waited on, timed out and signalled, as JUCE's")
{
    for (bool manual : { false, true })
    {
        juce::WaitableEvent j (manual);
        kf::WaitableEvent k (manual);
        std::vector<int> jr, kr;
        auto run = [] (auto& e, std::vector<int>& r)
        {
            r.push_back (e.wait (0));
            e.signal();
            r.push_back (e.wait (0));
            r.push_back (e.wait (0));
            e.reset();
            r.push_back (e.wait (5));
            e.signal(); e.signal();
            r.push_back (e.wait (0));
            r.push_back (e.wait (0));
        };
        run (j, jr);
        run (k, kr);
        CHECK_EQ (jr, kr);
    }
}

TEST ("messages (0194, layer 4): posted by kf and by JUCE from several threads at once, run on JUCE's message thread in the order posted")
{
    std::vector<std::pair<int, int>> got;
    std::atomic<int> notOnMessageThread { 0 };
    juce::WaitableEvent go (true);
    std::atomic<int> finished { 0 };
    for (int who = 0; who < 4; ++who)
        kf::Thread::launch ([&, who]
        {
            go.wait (-1);
            for (int i = 0; i < 400; ++i)
            {
                auto f = [&, who, i]
                {
                    if (! juce::MessageManager::existsAndIsCurrentThread() || ! kf::messages::isThisTheMessageThread()) ++notOnMessageThread;
                    got.push_back ({ who, i });
                };
                if ((i + who) % 2 == 0) kf::messages::post (f);
                else juce::MessageManager::callAsync (f);
            }
            ++finished;
        });
    go.signal();
    for (int i = 0; i < 1000 && (finished < 4 || got.size() < 1600); ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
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
        const auto now = juce::Time::getMillisecondCounterHiRes();
        if (last > 0) gaps.push_back (now - last);
        last = now;
        ++count;
        if (! juce::MessageManager::existsAndIsCurrentThread()) ++offThread;
        if (block > 0) { juce::Thread::sleep (block); block = 0; }
    }
    double last = 0;
    std::vector<double> gaps;
    int count = 0, offThread = 0, block = 0;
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
    const int intervals[] = { 1, 10, 16, 33, 40, 100, 250 };
    std::vector<std::unique_ptr<Ticker<juce::Timer>>> js;
    std::vector<std::unique_ptr<Ticker<kf::Timer>>> ks;
    for (int ms : intervals)
    {
        js.push_back (std::make_unique<Ticker<juce::Timer>>());
        ks.push_back (std::make_unique<Ticker<kf::Timer>>());
        js.back()->startTimer (ms);
        ks.back()->startTimer (ms);
        CHECK_EQ (js.back()->getTimerInterval(), ks.back()->getTimerInterval());
        CHECK_EQ (js.back()->isTimerRunning(), ks.back()->isTimerRunning());
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (3000);
    for (size_t i = 0; i < std::size (intervals); ++i)
    {
        const auto& j = *js[i];
        const auto& k = *ks[i];
        std::printf ("  every %3d ms, for 3 s: JUCE's %4d times (median gap %.1f ms), Kalibre's %4d (%.1f ms)\n",
                     intervals[i], j.count, median (j.gaps), k.count, median (k.gaps));
        CHECK (std::abs (j.count - k.count) <= std::max (3, j.count / 8));
        CHECK (std::abs (median (j.gaps) - median (k.gaps)) <= std::max (2.0, intervals[i] * 0.1));
        CHECK_EQ (k.offThread, 0);
    }
    // Stopped, as JUCE's: nothing more.
    for (auto& k : ks) k->stopTimer();
    for (auto& j : js) j->stopTimer();
    CHECK (! ks[0]->isTimerRunning());
    const int was = ks[1]->count;
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    CHECK_EQ (ks[1]->count, was);
}

TEST ("timers (0194, layer 4): after the message thread is held up, kf's catch up as JUCE's do: once, not in a burst")
{
    Ticker<juce::Timer> j, holder;
    Ticker<kf::Timer> k;
    j.startTimer (10);
    k.startTimer (10);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    // One callback holds the message thread for 300 ms, as a slow dialog might.
    holder.block = 300;
    holder.startTimer (1);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    holder.stopTimer();
    const int jBefore = j.count, kBefore = k.count;
    juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
    std::printf ("  in the 40 ms after: JUCE's %d, Kalibre's %d\n", j.count - jBefore, k.count - kBefore);
    CHECK (std::abs ((j.count - jBefore) - (k.count - kBefore)) <= 2);
    CHECK (k.count - kBefore <= 6);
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
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        late.stopTimer(); early.stopTimer(); again.stopTimer();
        log.push_back ("end");
    };
    struct J final : public juce::Timer { std::vector<std::string>* log; std::string name; void timerCallback() override { log->push_back (name); stopTimer(); } };
    struct K final : public kf::Timer { std::vector<std::string>* log; std::string name; void timerCallback() override { log->push_back (name); stopTimer(); } };
    std::vector<std::string> jl, kl;
    J j1, j2, j3; K k1, k2, k3;
    j1.log = j2.log = j3.log = &jl; k1.log = k2.log = k3.log = &kl;
    j1.name = k1.name = "150"; j2.name = k2.name = "10"; j3.name = k3.name = "60";
    script (j1, j2, j3, jl);
    script (k1, k2, k3, kl);
    CHECK_EQ (jl, kl);
    CHECK_EQ (kl, (std::vector<std::string> { "10", "60", "150", "end" }));
}

TEST ("timers (0194, layer 4): started from another thread, stopped and restarted in a callback, callAfterDelay in order, as JUCE's")
{
    auto script = [] (auto& timerA, auto& timerB, auto callAfterDelay, std::vector<std::string>& log)
    {
        juce::WaitableEvent started;
        // Spaced 70 ms and more apart: CI's busy Mac ran JUCE's own late enough
        // to swap events 5 ms apart (Build of 7059ad9), so the order checked is
        // the timers', not the machine's.
        kf::Thread::launch ([&] { timerA.startTimer (150); started.signal(); });
        started.wait (5000);
        timerB.startTimer (5);
        callAfterDelay (220, [&log] { log.push_back ("after 220"); });
        callAfterDelay (500, [&log] { log.push_back ("after 500"); });
        juce::MessageManager::getInstance()->runDispatchLoopUntil (700);
    };
    struct JA final : public juce::Timer { std::vector<std::string>* log; void timerCallback() override { log->push_back ("A"); stopTimer(); } };
    struct KA final : public kf::Timer { std::vector<std::string>* log; void timerCallback() override { log->push_back ("A"); stopTimer(); } };
    struct JB final : public juce::Timer { std::vector<std::string>* log; int n = 0;
        void timerCallback() override { log->push_back ("B"); if (++n == 2) startTimer (300); if (n == 3) stopTimer(); } };
    struct KB final : public kf::Timer { std::vector<std::string>* log; int n = 0;
        void timerCallback() override { log->push_back ("B"); if (++n == 2) startTimer (300); if (n == 3) stopTimer(); } };
    // CI's busy Mac has also held the message thread up for 150 ms and more
    // in one half or the other (JUCE's, Build of d4efd5f; Kalibre's, of
    // 1406cce), which reorders any timers: so each side gets three tries
    // to show its order undisturbed, and both must.
    const std::vector<std::string> expected { "B", "B", "A", "after 220", "B", "after 500" };
    std::vector<std::string> jl, kl;
    for (int attempt = 0; attempt < 3 && jl != expected; ++attempt)
    {
        jl.clear();
        JA ja; JB jb;
        ja.log = jb.log = &jl;
        script (ja, jb, [] (int ms, std::function<void()> f) { juce::Timer::callAfterDelay (ms, std::move (f)); }, jl);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
    for (int attempt = 0; attempt < 3 && kl != expected; ++attempt)
    {
        kl.clear();
        KA ka; KB kb;
        ka.log = kb.log = &kl;
        script (ka, kb, [] (int ms, std::function<void()> f) { kf::Timer::callAfterDelay (ms, std::move (f)); }, kl);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
    // JUCE's own held up all three times (CI's Mac, Build of bb5a95b: A
    // first) says the machine was busy, not that Kalibre's differ: the order
    // JUCE's keeps undisturbed is what Kalibre's must keep.
    if (jl == expected)
        CHECK_EQ (jl, kl);
    else
        std::printf ("    JUCE's own timers were held up three times running, so only Kalibre's order is checked\n");
    CHECK_EQ (kl, expected);
}

TEST ("messages (0194, layer 4): an async update comes where it was first asked for among the messages, once, as JUCE's")
{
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
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    CHECK_EQ (log, (std::vector<std::string> { "1", "kf update", "juce update", "2", "3" }));
    CHECK_EQ (ju.isUpdatePending(), ku.isUpdatePending());

    log.clear();
    ju.triggerAsyncUpdate(); ku.triggerAsyncUpdate();
    ju.cancelPendingUpdate(); ku.cancelPendingUpdate();
    CHECK_EQ (ju.isUpdatePending(), ku.isUpdatePending());
    ju.triggerAsyncUpdate(); ku.triggerAsyncUpdate();
    ju.handleUpdateNowIfNeeded(); ku.handleUpdateNowIfNeeded();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    CHECK_EQ (log, (std::vector<std::string> { "juce update", "kf update" }));
}

namespace
{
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
    auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (20); };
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
    const auto j = runChanges<juce::ChangeBroadcaster, JL>();
    const auto k = runChanges<kf::ChangeBroadcaster, KL>();
    CHECK_EQ (j, k);
    CHECK (! k.empty());
}
