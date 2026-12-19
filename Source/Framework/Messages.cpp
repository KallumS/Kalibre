// kf::messages, Timer, AsyncUpdater and ChangeBroadcaster (decision 0194, layer 4):
// JUCE's ways, kept step for step where order and timing depend on them.
// docs/framework/threads.md.
#include "Messages.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <limits>
#include <memory>
#include <mutex>
#include <utility>

namespace kf
{

//==============================================================================
namespace
{
std::atomic<messages::Loop*> appLoop { nullptr };

// kf's own loop, for when the app gives none. Never deleted: a thread may post
// to it while the program ends.
struct OwnLoop
{
    std::mutex mutex;
    std::condition_variable arrived;
    std::deque<std::function<void()>> queue;
    std::atomic<Thread::ThreadID> thread { nullptr };
};

OwnLoop& own()
{
    static auto* loop = new OwnLoop();
    return *loop;
}

// As JUCE's Time::getMillisecondCounter: milliseconds, wrapping at 2^32.
uint32_t millisecondCounter()
{
    using namespace std::chrono;
    return (uint32_t) duration_cast<milliseconds> (steady_clock::now().time_since_epoch()).count();
}
} // namespace

void messages::setLoop (Loop* loop) { appLoop = loop; }
messages::Loop* messages::getLoop() { return appLoop; }

bool messages::post (std::function<void()> f)
{
    if (auto* loop = appLoop.load()) return loop->post (std::move (f));
    auto& l = own();
    {
        std::lock_guard<std::mutex> lock (l.mutex);
        l.queue.push_back (std::move (f));
    }
    l.arrived.notify_one();
    return true;
}

bool messages::watchFile (int descriptor, std::function<void (int)> ready)
{
    if (auto* loop = appLoop.load()) return loop->watch (descriptor, std::move (ready));
    return false;
}

void messages::unwatchFile (int descriptor)
{
    if (auto* loop = appLoop.load()) loop->unwatch (descriptor);
}

bool messages::isThisTheMessageThread()
{
    if (auto* loop = appLoop.load()) return loop->isMessageThread();
    const auto id = own().thread.load();
    return id != nullptr && id == Thread::getCurrentThreadId();
}

void messages::becomeMessageThread() { own().thread = Thread::getCurrentThreadId(); }

//==============================================================================
// The message thread held (0199 layer 7, piece 5c), as JUCE's MessageManager::Lock:
// a message posted that, when the message thread reaches it, says so and waits
// there until it's let go.
namespace
{
struct LockingMessage
{
    enum class State { pending, locked, aborted, unlocked };

    void run()
    {
        std::unique_lock l (mutex);
        if (state == State::aborted) return;
        state = State::locked;
        condition.notify_all();
        condition.wait (l, [&] { return state != State::locked; });
    }
    State waitUntilLockedOrAborted()
    {
        std::unique_lock l (mutex);
        condition.wait (l, [&] { return state == State::locked || state == State::aborted; });
        return state;
    }
    void unlock()
    {
        const std::scoped_lock l (mutex);
        state = State::unlocked;
        condition.notify_all();
    }

    State state = State::pending;
    std::mutex mutex;
    std::condition_variable condition;
};

// JUCE's MessageManager's own: how many locks the holding thread has, which
// thread, and the message the message thread waits in. Touched only by the
// thread holding it (each hand-over goes through the messages' own locks).
struct Held
{
    std::atomic<Thread::ThreadID> thread { nullptr };
    int count = 0;
    std::shared_ptr<LockingMessage> message;
};

Held& held()
{
    static auto* h = new Held();   // never deleted, as the loop isn't
    return *h;
}
} // namespace

bool messages::currentThreadHoldsMessageThread()
{
    return isThisTheMessageThread() || held().thread.load() == Thread::getCurrentThreadId();
}

// As JUCE's MessageManagerLock with no thread: tried until it holds (a try fails
// only when the message couldn't be posted, and is tried again at once).
messages::MessageThreadLock::MessageThreadLock()
{
    while (! tryEnter()) {}
    locked = true;
}

messages::MessageThreadLock::~MessageThreadLock()
{
    while (depth > 0) exit();
}

bool messages::MessageThreadLock::tryEnter()
{
    std::unique_lock l (mutex);
    auto& h = held();
    if (currentThreadHoldsMessageThread())
    {
        ++depth;
        ++h.count;
        return true;
    }
    auto message = std::make_shared<LockingMessage>();
    l.unlock();
    const bool isLocked = post ([message] { message->run(); })
                       && message->waitUntilLockedOrAborted() == LockingMessage::State::locked;
    l.lock();
    if (! isLocked) return false;
    depth = 1;
    h.count = 1;
    h.message = message;
    h.thread = Thread::getCurrentThreadId();
    return true;
}

void messages::MessageThreadLock::exit()
{
    std::shared_ptr<LockingMessage> toUnlock;
    {
        const std::scoped_lock l (mutex);
        if (depth <= 0) return;
        --depth;
        auto& h = held();
        if (--h.count == 0)
        {
            h.thread = nullptr;
            toUnlock = std::exchange (h.message, nullptr);
        }
    }
    if (toUnlock != nullptr) toUnlock->unlock();
}

void messages::runDispatchLoopUntil (int milliseconds)
{
    if (auto* loop = appLoop.load()) { loop->runDispatchLoopUntil (milliseconds); return; }
    becomeMessageThread();
    auto& l = own();
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (milliseconds);
    for (;;)
    {
        std::function<void()> next;
        {
            std::unique_lock<std::mutex> lock (l.mutex);
            if (! l.arrived.wait_until (lock, end, [&] { return ! l.queue.empty(); })) return;
            next = std::move (l.queue.front());
            l.queue.pop_front();
        }
        if (next) next();
        if (std::chrono::steady_clock::now() >= end) return;
    }
}

//==============================================================================
struct AsyncUpdater::Pending
{
    explicit Pending (AsyncUpdater& o) : owner (o) {}
    AsyncUpdater& owner;
    std::atomic<int> shouldDeliver { 0 };
    // Its message, made once where the app's loop can (JUCE's, as JUCE's own
    // AsyncUpdater makes one): posting it again makes nothing.
    std::unique_ptr<messages::Prepared> message;

    static void deliver (Pending& p)
    {
        int one = 1;
        if (p.shouldDeliver.compare_exchange_strong (one, 0))
            p.owner.handleAsyncUpdate();
    }
};

AsyncUpdater::AsyncUpdater() : pending (std::make_shared<Pending> (*this))
{
    if (auto* loop = appLoop.load())
    {
        // Held weakly: the message may outlive this, waiting in the queue.
        std::weak_ptr<Pending> weak = pending;
        pending->message = loop->prepare ([weak] { if (auto p = weak.lock()) Pending::deliver (*p); });
    }
}

AsyncUpdater::~AsyncUpdater() { pending->shouldDeliver = 0; }

void AsyncUpdater::triggerAsyncUpdate()
{
    int expected = 0;
    if (! pending->shouldDeliver.compare_exchange_strong (expected, 1)) return;
    bool posted = false;
    if (pending->message != nullptr) posted = pending->message->post();
    else
    {
        auto p = pending;
        posted = messages::post ([p] { Pending::deliver (*p); });
    }
    if (! posted) cancelPendingUpdate();   // as JUCE's: no queue, nothing waiting
}

void AsyncUpdater::cancelPendingUpdate() noexcept { pending->shouldDeliver = 0; }

void AsyncUpdater::handleUpdateNowIfNeeded()
{
    if (pending->shouldDeliver.exchange (0) != 0) handleAsyncUpdate();
}

bool AsyncUpdater::isUpdatePending() const noexcept { return pending->shouldDeliver != 0; }

//==============================================================================
ChangeBroadcaster::ChangeBroadcaster() noexcept { callback.owner = this; }
ChangeBroadcaster::~ChangeBroadcaster() = default;

void ChangeBroadcaster::addChangeListener (ChangeListener* l)
{
    auto& list = listeners->list;
    if (std::find (list.begin(), list.end(), l) == list.end()) list.push_back (l);
    anyListeners = true;
}

void ChangeBroadcaster::removeChangeListener (ChangeListener* l)
{
    auto& list = listeners->list;
    const auto found = std::find (list.begin(), list.end(), l);
    if (found != list.end())
    {
        const auto index = (size_t) (found - list.begin());
        list.erase (found);
        // As JUCE's ListenerList: a call under way skips it if it hadn't come to it.
        for (auto* it : listeners->iterators)
        {
            if (index < it->end) --it->end;
            if (index <= it->index) --it->index;   // may wrap below 0: the loop's ++ brings it back
        }
    }
    anyListeners = ! list.empty();
}

void ChangeBroadcaster::removeAllChangeListeners()
{
    listeners->list.clear();
    for (auto* it : listeners->iterators) it->end = 0;
    anyListeners = false;
}

void ChangeBroadcaster::sendChangeMessage()
{
    if (anyListeners) callback.triggerAsyncUpdate();
}

void ChangeBroadcaster::sendSynchronousChangeMessage()
{
    callback.cancelPendingUpdate();
    callListeners();
}

void ChangeBroadcaster::dispatchPendingMessages() { callback.handleUpdateNowIfNeeded(); }

void ChangeBroadcaster::callListeners()
{
    // Kept alive even if this broadcaster is deleted by a listener.
    auto d = listeners;
    Iterator it;
    it.end = d->list.size();
    d->iterators.push_back (&it);
    struct Done
    {
        Listeners& d; Iterator* it;
        ~Done() { d.iterators.erase (std::remove (d.iterators.begin(), d.iterators.end(), it), d.iterators.end()); }
    } done { *d, &it };
    for (; it.index < it.end; ++it.index)
        d->list[it.index]->changeListenerCallback (this);
}

void ChangeBroadcaster::Callback::handleAsyncUpdate() { owner->callListeners(); }

//==============================================================================
// JUCE's timer thread, step for step: the timers in a queue by how long until each
// is due; a thread that counts them down and, when the first is due, posts one
// message that calls every due timer (for up to 100 ms), then waits for it (posting
// again if it hasn't come in 300 ms).
class Timer::TimerThread final : private Thread,
                                 private Thread::Listener
{
public:
    TimerThread() : Thread ("Kalibre: Timer")
    {
        timers.reserve (32);
        addListener (this);
    }

    ~TimerThread() override
    {
        {
            std::lock_guard<std::recursive_mutex> sl (lock);
            isShuttingDown = true;
        }
        stopThread (-1);
        removeListener (this);
    }

    void startTimer (Timer* t, int interval)
    {
        std::lock_guard<std::recursive_mutex> sl (lock);
        if (t->timerPeriodMs.exchange (interval) > 0) resetTimerCounter (t);
        else addTimer (t);
    }

    void stopTimer (Timer* t)
    {
        if (! t->isTimerRunning()) return;
        std::lock_guard<std::recursive_mutex> sl (lock);
        if (t->timerPeriodMs.exchange (0) > 0) removeTimer (t);
    }

    void callTimers()
    {
        const auto timeout = millisecondCounter() + 100;
        std::unique_lock<std::recursive_mutex> sl (lock);

        while (! isShuttingDown && ! timers.empty())
        {
            auto& first = timers.front();
            if (first.countdownMs > 0) break;

            auto* timer = first.timer;
            first.countdownMs = timer->getTimerInterval();
            shuffleTimerBackInQueue (0);

            sl.unlock();
            try { timer->timerCallback(); }
            catch (...) {}
            sl.lock();

            if (millisecondCounter() > timeout) break;
        }

        callbackArrived.signal();
        notify();
    }

    static std::shared_ptr<TimerThread> get (bool create)
    {
        static std::mutex* m = new std::mutex();
        static auto* instance = new std::weak_ptr<TimerThread>();
        std::lock_guard<std::mutex> l (*m);
        auto p = instance->lock();
        if (! p && create)
        {
            p = std::make_shared<TimerThread>();
            *instance = p;
        }
        return p;
    }

private:
    struct TimerCountdown
    {
        Timer* timer;
        int countdownMs;
    };

    std::recursive_mutex lock;
    std::vector<TimerCountdown> timers;
    bool isShuttingDown = false;
    WaitableEvent callbackArrived;
    // When the thread last counted every timer down (under the lock). A timer started
    // or restarted since is given that time back, so it's never early: JUCE's isn't, and
    // comes early when its thread was held back (Build 897, CI's Mac; 0199 layer 7).
    uint32_t lastCount = millisecondCounter();

    static int since (uint32_t then, uint32_t now)
    {
        return (int) (now >= then ? (now - then) : (std::numeric_limits<uint32_t>::max() - (then - now)));
    }
    int sinceLastCount() const { return std::max (0, since (lastCount, millisecondCounter())); }

    void run() override
    {
        auto postCall = [] { return messages::post ([] { Timer::callPendingTimersSynchronously(); }); };

        while (! threadShouldExit())
        {
            const auto timeUntilFirstTimer = countDown();

            if (timeUntilFirstTimer <= 0)
            {
                if (! callbackArrived.wait (0))
                {
                    postCall();
                    if (callbackArrived.wait (300) || threadShouldExit()) continue;
                    postCall();
                }
            }

            wait (std::clamp (timeUntilFirstTimer, 1, 100));
        }
    }

    void exitSignalSent() override { callbackArrived.signal(); }

    void addTimer (Timer* t)
    {
        const auto pos = timers.size();
        // Not counting yet (the thread not started, or started but not yet run): it counts
        // from now, its first count taking off only what passed since.
        if (! isThreadRunning()) lastCount = millisecondCounter();
        timers.push_back ({ t, t->getTimerInterval() + sinceLastCount() });
        t->positionInQueue = pos;
        shuffleTimerForwardInQueue (pos);
        tryStartThread();
        notify();
    }

    void removeTimer (Timer* t)
    {
        const auto pos = t->positionInQueue;
        const auto lastIndex = timers.size() - 1;
        for (auto i = pos; i < lastIndex; ++i)
        {
            timers[i] = timers[i + 1];
            timers[i].timer->positionInQueue = i;
        }
        timers.pop_back();
    }

    void resetTimerCounter (Timer* t) noexcept
    {
        const auto pos = t->positionInQueue;
        const auto lastCountdown = timers[pos].countdownMs;
        const auto newCountdown = t->getTimerInterval() + sinceLastCount();
        if (newCountdown != lastCountdown)
        {
            timers[pos].countdownMs = newCountdown;
            if (newCountdown > lastCountdown) shuffleTimerBackInQueue (pos);
            else shuffleTimerForwardInQueue (pos);
            notify();
        }
    }

    void shuffleTimerBackInQueue (size_t pos)
    {
        const auto numTimers = timers.size();
        if (pos < numTimers - 1)
        {
            auto t = timers[pos];
            for (;;)
            {
                const auto next = pos + 1;
                if (next == numTimers || timers[next].countdownMs >= t.countdownMs) break;
                timers[pos] = timers[next];
                timers[pos].timer->positionInQueue = pos;
                ++pos;
            }
            timers[pos] = t;
            t.timer->positionInQueue = pos;
        }
    }

    void shuffleTimerForwardInQueue (size_t pos)
    {
        if (pos > 0)
        {
            auto t = timers[pos];
            while (pos > 0)
            {
                auto& prev = timers[pos - 1];
                if (prev.countdownMs <= t.countdownMs) break;
                timers[pos] = prev;
                timers[pos].timer->positionInQueue = pos;
                --pos;
            }
            timers[pos] = t;
            t.timer->positionInQueue = pos;
        }
    }

    // Every timer counted down by the time since the last count, and how long until the
    // first is due (JUCE's getTimeUntilFirstTimer, the time taken under the lock).
    int countDown()
    {
        std::lock_guard<std::recursive_mutex> sl (lock);
        const auto now = millisecondCounter();
        const int elapsed = since (lastCount, now);
        lastCount = now;
        if (timers.empty()) return 1000;
        for (auto& t : timers) t.countdownMs -= elapsed;
        return timers.front().countdownMs;
    }

    void tryStartThread()
    {
        if (isThreadRunning() || timers.empty() || isShuttingDown) return;
        startThread (Priority::high);
    }
};

Timer::Timer() noexcept : timerThread (TimerThread::get (true)) {}
Timer::Timer (const Timer&) noexcept : timerThread (TimerThread::get (true)) {}

Timer::~Timer() { stopTimer(); }

void Timer::startTimer (int interval) noexcept { timerThread->startTimer (this, std::max (1, interval)); }

void Timer::startTimerHz (int timesPerSecond) noexcept
{
    if (timesPerSecond > 0) startTimer (1000 / timesPerSecond);
    else stopTimer();
}

void Timer::stopTimer() noexcept { timerThread->stopTimer (this); }

void Timer::callPendingTimersSynchronously()
{
    if (auto t = TimerThread::get (false)) t->callTimers();
}

namespace
{
struct LambdaInvoker final : private Timer
{
    LambdaInvoker (int milliseconds, std::function<void()> f) : function (std::move (f)) { startTimer (milliseconds); }
    ~LambdaInvoker() override { stopTimer(); }
    void timerCallback() override
    {
        if (function) function();   // as JUCE's: called, then deleted
        delete this;
    }
    std::function<void()> function;
};
} // namespace

void Timer::callAfterDelay (int milliseconds, std::function<void()> f)
{
    new LambdaInvoker (milliseconds, std::move (f));
}

} // namespace kf
