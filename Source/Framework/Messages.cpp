// kf::messages, Timer, AsyncUpdater and ChangeBroadcaster (decision 0194, layer 4;
// written again for Kalibre, 0201): where messages go, the message thread held, updates,
// change messages and timers, by the rules in Messages.h and docs/framework/threads.md.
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
// Where messages go: the app's loop if it gave one, else kf's own.

namespace
{
std::atomic<messages::Loop*> appLoop { nullptr };

struct OwnLoop
{
    std::mutex mutex;
    std::condition_variable arrived;
    std::deque<std::function<void()>> waiting;
    std::atomic<Thread::ThreadID> thread { nullptr };
};

// Never deleted: a thread may post while the program ends.
OwnLoop& ownLoop()
{
    static auto* const loop = new OwnLoop();
    return *loop;
}

// Milliseconds on the steady clock, wrapping at 2^32.
uint32_t nowMs()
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
    auto& own = ownLoop();
    {
        const std::lock_guard<std::mutex> l (own.mutex);
        own.waiting.push_back (std::move (f));
    }
    own.arrived.notify_one();
    return true;
}

bool messages::watchFile (int descriptor, std::function<void (int)> ready)
{
    auto* loop = appLoop.load();
    return loop != nullptr && loop->watch (descriptor, std::move (ready));
}

void messages::unwatchFile (int descriptor)
{
    if (auto* loop = appLoop.load()) loop->unwatch (descriptor);
}

bool messages::isThisTheMessageThread()
{
    if (auto* loop = appLoop.load()) return loop->isMessageThread();
    const auto thread = ownLoop().thread.load();
    return thread != nullptr && thread == Thread::getCurrentThreadId();
}

void messages::becomeMessageThread() { ownLoop().thread = Thread::getCurrentThreadId(); }

void messages::runDispatchLoopUntil (int milliseconds)
{
    if (auto* loop = appLoop.load())
    {
        loop->runDispatchLoopUntil (milliseconds);
        return;
    }
    becomeMessageThread();
    auto& own = ownLoop();
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds (milliseconds);
    for (;;)
    {
        std::function<void()> next;
        {
            std::unique_lock<std::mutex> l (own.mutex);
            if (! own.arrived.wait_until (l, until, [&own] { return ! own.waiting.empty(); })) return;
            next = std::move (own.waiting.front());
            own.waiting.pop_front();
        }
        if (next) next();
        if (std::chrono::steady_clock::now() >= until) return;   // (after one message at least)
    }
}

//==============================================================================
// The message thread held: a message posted to it that, when the message thread comes to
// it, says so and keeps it there until it's let go.

namespace
{
struct Stop
{
    enum class State { waiting, holding, missed, letGo };

    // On the message thread.
    void reached()
    {
        std::unique_lock<std::mutex> l (mutex);
        if (state == State::missed) return;
        state = State::holding;
        changed.notify_all();
        changed.wait (l, [this] { return state != State::holding; });
    }

    State waitUntilHeld()
    {
        std::unique_lock<std::mutex> l (mutex);
        changed.wait (l, [this] { return state == State::holding || state == State::missed; });
        return state;
    }

    void letGo()
    {
        const std::lock_guard<std::mutex> l (mutex);
        state = State::letGo;
        changed.notify_all();
    }

    State state = State::waiting;
    std::mutex mutex;
    std::condition_variable changed;
};

// Which thread holds the message thread, how many locks it has, and where the message
// thread waits. Changed only by the thread holding it.
struct Holder
{
    std::atomic<Thread::ThreadID> thread { nullptr };
    int locks = 0;
    std::shared_ptr<Stop> stop;
};

Holder& holder()
{
    static auto* const h = new Holder();   // never deleted, as the loop isn't
    return *h;
}
} // namespace

bool messages::currentThreadHoldsMessageThread()
{
    return isThisTheMessageThread() || holder().thread.load() == Thread::getCurrentThreadId();
}

// Tried until it holds: a try fails only when the stop couldn't be posted.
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
    std::unique_lock<std::mutex> l (mutex);
    auto& h = holder();
    if (currentThreadHoldsMessageThread())   // held already: one lock more
    {
        ++depth;
        ++h.locks;
        return true;
    }
    auto stop = std::make_shared<Stop>();
    l.unlock();
    const bool held = post ([stop] { stop->reached(); }) && stop->waitUntilHeld() == Stop::State::holding;
    l.lock();
    if (! held) return false;
    depth = 1;
    h.locks = 1;
    h.stop = stop;
    h.thread = Thread::getCurrentThreadId();
    return true;
}

void messages::MessageThreadLock::exit()
{
    std::shared_ptr<Stop> last;
    {
        const std::lock_guard<std::mutex> l (mutex);
        if (depth <= 0) return;
        --depth;
        auto& h = holder();
        if (--h.locks == 0)
        {
            h.thread = nullptr;
            last = std::exchange (h.stop, nullptr);
        }
    }
    if (last != nullptr) last->letGo();
}

//==============================================================================
// Updates: a flag set once however many times it's asked, and one message that clears it
// and calls the update.

struct AsyncUpdater::Pending
{
    explicit Pending (AsyncUpdater& u) : updater (u) {}
    AsyncUpdater& updater;
    std::atomic<bool> asked { false };
    // Made once where the app's loop can, so asking again makes nothing (the audio
    // thread may ask).
    std::unique_ptr<messages::Prepared> message;

    void arrive()
    {
        bool was = true;
        if (asked.compare_exchange_strong (was, false)) updater.handleAsyncUpdate();
    }
};

AsyncUpdater::AsyncUpdater() : pending (std::make_shared<Pending> (*this))
{
    if (auto* loop = appLoop.load())
    {
        // Held weakly: the message may still be queued after this has gone.
        std::weak_ptr<Pending> weak = pending;
        pending->message = loop->prepare ([weak]
        {
            if (const auto p = weak.lock()) p->arrive();
        });
    }
}

AsyncUpdater::~AsyncUpdater() { pending->asked = false; }

void AsyncUpdater::triggerAsyncUpdate()
{
    bool was = false;
    if (! pending->asked.compare_exchange_strong (was, true)) return;   // already asked
    bool posted;
    if (pending->message != nullptr) posted = pending->message->post();
    else posted = messages::post ([p = pending] { p->arrive(); });
    if (! posted) cancelPendingUpdate();   // nowhere to go: nothing waits
}

void AsyncUpdater::cancelPendingUpdate() noexcept { pending->asked = false; }

void AsyncUpdater::handleUpdateNowIfNeeded()
{
    if (pending->asked.exchange (false)) handleAsyncUpdate();
}

bool AsyncUpdater::isUpdatePending() const noexcept { return pending->asked; }

//==============================================================================
// Change messages: each listener called in the order it was added. A call under way
// keeps its place in the list by index, moved when one before it is taken out, so a
// listener removed isn't called after and one added isn't called in it.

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
    if (const auto found = std::find (list.begin(), list.end(), l); found != list.end())
    {
        const auto at = (size_t) (found - list.begin());
        list.erase (found);
        for (auto* call : listeners->iterators)
        {
            if (at < call->end) --call->end;
            if (at <= call->index) --call->index;   // may go below 0: the call's next step brings it back
        }
    }
    anyListeners = ! list.empty();
}

void ChangeBroadcaster::removeAllChangeListeners()
{
    listeners->list.clear();
    for (auto* call : listeners->iterators) call->end = 0;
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
    const auto keep = listeners;   // alive even if a listener deletes this broadcaster
    Iterator call;
    call.end = keep->list.size();
    keep->iterators.push_back (&call);
    struct Finished
    {
        Listeners& l;
        Iterator* call;
        ~Finished() { l.iterators.erase (std::remove (l.iterators.begin(), l.iterators.end(), call), l.iterators.end()); }
    } finished { *keep, &call };
    for (; call.index < call.end; ++call.index)
        keep->list[call.index]->changeListenerCallback (this);
}

void ChangeBroadcaster::Callback::handleAsyncUpdate() { owner->callListeners(); }

//==============================================================================
// Timers. One thread keeps every running timer in a queue, soonest first, each with how
// long until it's due. It counts them all down together; when the first is due it posts
// one message, which calls every timer that's due (for up to 100 ms, each put back in the
// queue by its interval), and waits for that message to come, posting it again if it
// hasn't in 300 ms. A timer that comes due goes before any others due at the same moment;
// one started, or brought nearer, goes after them.

class Timer::TimerThread final : private Thread,
                                 private Thread::Listener
{
public:
    TimerThread() : Thread ("Kalibre: Timer")
    {
        queue.reserve (32);
        addListener (this);
    }

    ~TimerThread() override
    {
        {
            const std::lock_guard<std::recursive_mutex> l (lock);
            closing = true;
        }
        stopThread (-1);
        removeListener (this);
    }

    void startTimer (Timer* t, int interval)
    {
        const std::lock_guard<std::recursive_mutex> l (lock);
        if (t->timerPeriodMs.exchange (interval) > 0) restart (t);
        else add (t);
    }

    void stopTimer (Timer* t)
    {
        if (! t->isTimerRunning()) return;
        const std::lock_guard<std::recursive_mutex> l (lock);
        if (t->timerPeriodMs.exchange (0) > 0) remove (t);
    }

    // On the message thread: every timer that's due.
    void callTimers()
    {
        const auto giveUpAt = nowMs() + 100;
        std::unique_lock<std::recursive_mutex> l (lock);
        while (! closing && ! queue.empty() && queue.front().countdownMs <= 0)
        {
            auto* timer = queue.front().timer;
            queue.front().countdownMs = timer->getTimerInterval();
            settle (0);
            l.unlock();
            try { timer->timerCallback(); }
            catch (...) {}
            l.lock();
            if (nowMs() > giveUpAt) break;
        }
        messageCame.signal();
        notify();
    }

    static std::shared_ptr<TimerThread> get (bool make)
    {
        static auto* const m = new std::mutex();
        static auto* const theOne = new std::weak_ptr<TimerThread>();
        const std::lock_guard<std::mutex> l (*m);
        auto thread = theOne->lock();
        if (thread == nullptr && make)
        {
            thread = std::make_shared<TimerThread>();
            *theOne = thread;
        }
        return thread;
    }

private:
    struct Waiting
    {
        Timer* timer;
        int countdownMs;
    };

    std::recursive_mutex lock;
    std::vector<Waiting> queue;
    bool closing = false;
    WaitableEvent messageCame;
    // When the queue was last counted down (under the lock). A timer started since is
    // given that time back, so it's never early, even when this thread was held back
    // (Build 897, CI's Mac; 0199 layer 7).
    uint32_t countedAt = nowMs();

    // Milliseconds from one reading of the clock to a later one, across its wrap.
    static int between (uint32_t then, uint32_t now)
    {
        return (int) (now >= then ? now - then : std::numeric_limits<uint32_t>::max() - (then - now));
    }
    int sinceCounted() const { return std::max (0, between (countedAt, nowMs())); }

    void run() override
    {
        const auto postCall = [] { return messages::post ([] { Timer::callPendingTimersSynchronously(); }); };
        while (! threadShouldExit())
        {
            const int untilFirst = countDown();
            if (untilFirst <= 0 && ! messageCame.wait (0))
            {
                postCall();
                if (messageCame.wait (300) || threadShouldExit()) continue;
                postCall();
            }
            wait (std::clamp (untilFirst, 1, 100));
        }
    }

    void exitSignalSent() override { messageCame.signal(); }

    // Every timer counted down by the time since the last count; how long until the first.
    int countDown()
    {
        const std::lock_guard<std::recursive_mutex> l (lock);
        const auto now = nowMs();
        const int passed = between (countedAt, now);
        countedAt = now;
        if (queue.empty()) return 1000;
        for (auto& w : queue) w.countdownMs -= passed;
        return queue.front().countdownMs;
    }

    void put (size_t at, const Waiting& w)
    {
        queue[at] = w;
        w.timer->positionInQueue = at;
    }

    // The one at `at` moved to its place: in front of later ones, behind others as soon.
    // (The rest are in order: all are counted down together.)
    void settle (size_t at)
    {
        const auto moving = queue[at];
        while (at > 0 && queue[at - 1].countdownMs > moving.countdownMs)
        {
            put (at, queue[at - 1]);
            --at;
        }
        while (at + 1 < queue.size() && queue[at + 1].countdownMs < moving.countdownMs)
        {
            put (at, queue[at + 1]);
            ++at;
        }
        put (at, moving);
    }

    void add (Timer* t)
    {
        // The thread not counting yet: this one counts from now.
        if (! isThreadRunning()) countedAt = nowMs();
        queue.push_back ({ t, t->getTimerInterval() + sinceCounted() });
        settle (queue.size() - 1);
        if (! isThreadRunning() && ! closing) startThread (Priority::high);
        notify();
    }

    void remove (Timer* t)
    {
        queue.erase (queue.begin() + (std::ptrdiff_t) t->positionInQueue);
        for (auto i = t->positionInQueue; i < queue.size(); ++i) queue[i].timer->positionInQueue = i;
    }

    void restart (Timer* t)
    {
        auto& w = queue[t->positionInQueue];
        const int countdown = t->getTimerInterval() + sinceCounted();
        if (countdown == w.countdownMs) return;
        w.countdownMs = countdown;
        settle (t->positionInQueue);
        notify();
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
    if (const auto thread = TimerThread::get (false)) thread->callTimers();
}

namespace
{
// A function called once, after a while, and then gone.
struct Later final : private Timer
{
    Later (int milliseconds, std::function<void()> f) : function (std::move (f)) { startTimer (milliseconds); }
    ~Later() override { stopTimer(); }
    void timerCallback() override
    {
        if (function) function();
        delete this;
    }
    std::function<void()> function;
};
} // namespace

void Timer::callAfterDelay (int milliseconds, std::function<void()> f)
{
    new Later (milliseconds, std::move (f));
}

} // namespace kf
