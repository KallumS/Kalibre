/*
    kf::messages, kf::Timer, kf::AsyncUpdater and kf::ChangeBroadcaster - Kalibre's own
    messages and timers (decision 0194, layer 4 of stage 3).
    docs/framework/threads.md explains them in full.

    The message thread is the window's thread: everything the window draws or
    is clicked runs there, one message at a time. kf::messages::post puts a
    function on its queue, as JUCE's MessageManager::callAsync does; a Timer
    calls back there every so many milliseconds, an AsyncUpdater once however
    many times it was asked, a ChangeBroadcaster each of its listeners: each the
    way JUCE's does it (JUCE's timer thread's algorithm, kept step for step, so
    timers come in the same order, as often, catching up the same way).

    Until Kalibre has a window of its own (a later stage), the message loop is
    JUCE's: the app hands it to kf at start (kf::messages::setLoop, in
    Source/App/MessageLoop.cpp), so this code has no JUCE. Where no loop has
    been given (the core tests, tools), kf runs its own: the thread that calls
    runDispatchLoopUntil is then the message thread.

    Not for the audio thread: posting makes a function, which allocates (as
    JUCE's did). An async update (and so a change message) asked for there
    makes nothing on JUCE's loop: its message is made once, as JUCE's is
    (Loop::prepare, 0199 layer 6).

    No JUCE. Proved against JUCE's in an app test (Tests/App/TestOwnThreads.cpp)
    and on its own (Tests/Framework/TestThreads.cpp).
*/

#pragma once

#include "Threads.h"

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace kf
{
namespace messages
{
    // A message made once and posted again and again, making nothing each time
    // (an async update's, as JUCE's own: 0199 layer 6, so one asked for on the
    // audio thread doesn't allocate).
    struct Prepared
    {
        virtual ~Prepared() = default;
        virtual bool post() = 0;
    };

    // The app's message loop (JUCE's, for now).
    struct Loop
    {
        virtual ~Loop() = default;
        virtual bool post (std::function<void()>) = 0;
        virtual bool isMessageThread() = 0;
        virtual void runDispatchLoopUntil (int milliseconds) = 0;
        // The message to post for an async update; nullptr: each post a function.
        virtual std::unique_ptr<Prepared> prepare (std::function<void()>) { return nullptr; }
        // A file (a socket) read on the message thread when it has something
        // (Linux's, as JUCE's LinuxEventLoop::registerFdCallback); false where
        // the loop can't.
        virtual bool watch (int /*descriptor*/, std::function<void (int)>) { return false; }
        virtual void unwatch (int /*descriptor*/) {}
    };

    // The loop to use; nullptr: kf's own.
    void setLoop (Loop*);
    Loop* getLoop();

    // Runs the function on the message thread, after what's already queued.
    // False if there's no loop to take it (shutting down).
    bool post (std::function<void()>);
    bool isThisTheMessageThread();

    // ready is called on the message thread whenever the file has something to
    // read, until unwatched (the app's loop's; false with kf's own or none).
    bool watchFile (int descriptor, std::function<void (int)> ready);
    void unwatchFile (int descriptor);

    // kf's own loop, where the app gave none: the calling thread becomes the
    // message thread and runs messages for this long.
    void runDispatchLoopUntil (int milliseconds);
    void becomeMessageThread();

    // The message thread held still while another thread works on what's its
    // (0199 layer 7, piece 5c), as JUCE's MessageManagerLock with no thread to
    // watch: made on the message thread, or on a thread already holding it, it
    // holds at once; made on another, it posts a message and waits until the
    // message thread reaches it (after what was queued before) and stops there,
    // running nothing more until the last lock on that thread goes. Two threads
    // asking take turns. Never on the audio thread; never while the message
    // thread waits for this one (it would wait for ever, as JUCE's would).
    class MessageThreadLock
    {
    public:
        MessageThreadLock();
        ~MessageThreadLock();
        MessageThreadLock (const MessageThreadLock&) = delete;
        MessageThreadLock& operator= (const MessageThreadLock&) = delete;
        bool lockWasGained() const noexcept { return locked; }

    private:
        bool tryEnter();
        void exit();
        std::mutex mutex;
        int depth = 0;
        bool locked = false;
    };

    // True on the message thread, or on the thread holding it with a
    // MessageThreadLock (JUCE's currentThreadHasLockedMessageManager).
    bool currentThreadHoldsMessageThread();
}

//==============================================================================
class AsyncUpdater
{
public:
    AsyncUpdater();
    virtual ~AsyncUpdater();

    virtual void handleAsyncUpdate() = 0;

    // From any thread: handleAsyncUpdate runs once on the message thread, however
    // many times this is called before it does.
    void triggerAsyncUpdate();
    void cancelPendingUpdate() noexcept;
    void handleUpdateNowIfNeeded();
    bool isUpdatePending() const noexcept;

private:
    struct Pending;
    std::shared_ptr<Pending> pending;

    AsyncUpdater (const AsyncUpdater&) = delete;
    AsyncUpdater& operator= (const AsyncUpdater&) = delete;
};

//==============================================================================
class ChangeBroadcaster;

class ChangeListener
{
public:
    virtual ~ChangeListener() = default;
    virtual void changeListenerCallback (ChangeBroadcaster* source) = 0;
};

class ChangeBroadcaster
{
public:
    ChangeBroadcaster() noexcept;
    virtual ~ChangeBroadcaster();

    // On the message thread. A listener is added once; one added during a call
    // isn't called in it, one removed during it isn't called after.
    void addChangeListener (ChangeListener*);
    void removeChangeListener (ChangeListener*);
    void removeAllChangeListeners();

    // From any thread: every listener called once, soon, on the message thread.
    void sendChangeMessage();
    void sendSynchronousChangeMessage();
    void dispatchPendingMessages();

private:
    struct Callback final : public AsyncUpdater
    {
        ChangeBroadcaster* owner = nullptr;
        void handleAsyncUpdate() override;
    };
    struct Iterator { size_t index = 0, end = 0; };
    struct Listeners
    {
        std::vector<ChangeListener*> list;
        std::vector<Iterator*> iterators;
    };

    Callback callback;
    std::shared_ptr<Listeners> listeners = std::make_shared<Listeners>();
    std::atomic<bool> anyListeners { false };

    void callListeners();

    ChangeBroadcaster (const ChangeBroadcaster&) = delete;
    ChangeBroadcaster& operator= (const ChangeBroadcaster&) = delete;
};

//==============================================================================
class Timer
{
protected:
    Timer() noexcept;
    Timer (const Timer&) noexcept;   // a copy isn't running

public:
    virtual ~Timer();

    virtual void timerCallback() = 0;

    // From any thread. At least 1 ms; starting a running timer starts its count again.
    void startTimer (int intervalMilliseconds) noexcept;
    void startTimerHz (int timesPerSecond) noexcept;   // 0 or less: stopped
    void stopTimer() noexcept;
    bool isTimerRunning() const noexcept { return timerPeriodMs > 0; }
    int getTimerInterval() const noexcept { return timerPeriodMs; }

    // The function, once, after this long, on the message thread.
    static void callAfterDelay (int milliseconds, std::function<void()>);
    // Every timer that's due, now, on this thread.
    static void callPendingTimersSynchronously();

    class TimerThread;

private:
    friend class TimerThread;
    size_t positionInQueue = (size_t) -1;
    std::atomic<int> timerPeriodMs { 0 };
    std::shared_ptr<TimerThread> timerThread;

    Timer& operator= (const Timer&) = delete;
};

} // namespace kf
