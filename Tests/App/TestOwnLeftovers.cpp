// The small leftovers of layer 6 (decision 0199, piece 6) against JUCE's: kf's timers,
// change messages and async updates beside JUCE's on JUCE's message loop (first calls
// after their interval, the order they come in, stopped and started in a callback and
// from another thread, JUCE's intervals; change messages folded into one; an update
// handled now or cancelled), and Kalibre's own classes on them, none on JUCE's.
//
// Since piece 8 of layer 7 (20 December) JUCE's side runs only while JUCE is here
// (KALIBRE_TESTS_ASK_JUCE); Kalibre's is held to what JUCE's always answered, written out
// or kept in Tests/App/References/leftovers/, on every system.
#include "Check.h"
#include "References.h"
#include "Chance.h"   // the same numbers on every system
#include "Clock.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "OwnTypesJuce.h"
#endif
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Folders.h"
#include "Messages.h"
#include "OwnTypes.h"
#include "Properties.h"
#include "Threads.h"

#include "BattlePass.h"
#include "Controller.h"
#include "DeviceRack.h"
#include "LibraryScanner.h"
#include "PluginApart.h"
#include "PluginPictures.h"
#include "ReaperScripts.h"
#include "StereoSplitProcessor.h"
#include "Surfaces.h"
#include "Warp.h"
#include "Arrange.h"
#include "Browser.h"
#include "LowerZone.h"
#include "MainHeld.h"   // the main view in a window of Kalibre's own (0199 layer 7, piece 8, step c)
#include "Mixer.h"
#include "PianoRoll.h"
#include "PluginManagerView.h"
#include "SampleEditor.h"
#include "TopBar.h"
#include "VideoView.h"
#include "Video.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_events/juce_events.h>
 #include <juce_data_structures/juce_data_structures.h>
 #if KF_MAC || KF_WINDOWS
  #include <juce_video/juce_video.h>
 #endif
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#if KALIBRE_TESTS_ASK_JUCE
 #define KAL_IS_JUCES(base, ...) std::is_base_of_v<juce::base, __VA_ARGS__>
#else
 #define KAL_IS_JUCES(base, ...) false   // JUCE gone: nothing can be JUCE's
#endif

namespace
{
namespace refs = kal::testing::references;
double nowMs() { return kf::time::msCounterHiRes(); }
void pump (int ms) { kf::messages::runDispatchLoopUntil (ms); }

// A timer of either kind that notes its calls.
template <typename Base>
struct Noted final : public Base
{
    std::function<void()> onCall;
    std::vector<double> calls;
    bool onMessageThread = true;
    ~Noted() override { Base::stopTimer(); }
    void timerCallback() override
    {
        calls.push_back (nowMs());
        onMessageThread = onMessageThread && kf::messages::isThisTheMessageThread();
        if (onCall) onCall();
    }
};
} // namespace

TEST ("stage 6 (0199, layer 6): a timer's first call comes after its interval, as JUCE's does, at the intervals Kalibre uses")
{
    // A 1 ms ticker on each side, as Kalibre always has timers running (the
    // controller's 30 a second, the meters'): each timer thread wakes every
    // millisecond, so the first call's delay is the timer's, not the thread's sleep.
    const std::vector<int> intervals { 10, 33, 41, 50, 100, 250, 500 };   // 41: 24 a second (the mixer)
    bool ok = false;
    std::vector<double> juceFirst, kfFirst;
    for (int attempt = 0; attempt < 8 && ! ok; ++attempt)   // 8 for a busy machine (3 weren't, 15 December)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        Noted<juce::Timer> jt;
        jt.startTimer (1);
        std::vector<std::unique_ptr<Noted<juce::Timer>>> js;
       #endif
        Noted<kf::Timer> kt;
        kt.startTimer (1);
        pump (30);
        std::vector<std::unique_ptr<Noted<kf::Timer>>> ks;
        std::vector<double> started;
        for (const int ms : intervals)
        {
           #if KALIBRE_TESTS_ASK_JUCE
            js.push_back (std::make_unique<Noted<juce::Timer>>());
           #endif
            ks.push_back (std::make_unique<Noted<kf::Timer>>());
            started.push_back (nowMs());
           #if KALIBRE_TESTS_ASK_JUCE
            js.back()->startTimer (ms);
           #endif
            ks.back()->startTimer (ms);
        }
        const auto end = nowMs() + 700;
        while (nowMs() < end) pump (10);
        juceFirst.clear(); kfFirst.clear();
        ok = true;
        for (size_t i = 0; i < intervals.size(); ++i)
        {
            const double k = ks[i]->calls.empty() ? -1 : ks[i]->calls.front() - started[i];
            kfFirst.push_back (std::round (k));
            // Never before its interval (a millisecond's rounding aside, as JUCE counts
            // whole milliseconds), and not long after: 40 ms for CI's busy machines.
            const auto inTime = [&] (double t) { return t >= intervals[i] - 2 && t <= intervals[i] + 40; };
            if (! inTime (k)) ok = false;
            CHECK (ks[i]->onMessageThread);
           #if KALIBRE_TESTS_ASK_JUCE
            const double j = js[i]->calls.empty() ? -1 : js[i]->calls.front() - started[i];
            juceFirst.push_back (std::round (j));
            if (! inTime (j)) ok = false;
            if (std::abs (j - k) > 20) ok = false;
            CHECK (js[i]->onMessageThread);
           #endif
        }
    }
    if (! ok) std::printf ("    first calls (ms): %s\n", check::describe (juceFirst, kfFirst).c_str());   // one text (Windows' compiler, Build 911)
    CHECK (ok);
}

TEST ("stage 6 (0199, layer 6): timers due together come in the order JUCE's do, through stops and restarts in a callback")
{
    // A, B and C every 40 ms, started in that order; A's first call stops B (due in
    // the same round, so it isn't called), C restarts itself each time, D (130 ms)
    // stops itself on its second call and E, started from D's first, comes 45 ms
    // after it: each well apart from the others, so the order is the timers'.
    auto script = [] (auto& a, auto& b, auto& c, auto& d, auto& e, std::vector<std::string>& log)
    {
        int aCalls = 0, dCalls = 0;
        a.onCall = [&] { log.push_back ("A"); if (++aCalls == 1) b.stopTimer(); };
        b.onCall = [&] { log.push_back ("B"); };
        c.onCall = [&] { log.push_back ("C"); c.startTimer (40); };
        d.onCall = [&] { log.push_back ("D"); if (++dCalls == 1) e.startTimer (45); else d.stopTimer(); };
        e.onCall = [&] { log.push_back ("E"); e.stopTimer(); };
        a.startTimer (40); b.startTimer (40); c.startTimer (40); d.startTimer (130);
        const auto end = nowMs() + 330;
        while (nowMs() < end) pump (5);
        a.stopTimer(); b.stopTimer(); c.stopTimer(); d.stopTimer(); e.stopTimer();
    };
    // How many rounds come in the time is the machine's (a busy timer queue holds
    // its later rounds up), so what's compared is the order: the first two rounds
    // (A then C, B stopped before its turn; then C first, as JUCE's queue puts a
    // timer called back behind those still due), E after D, and each timer's calls.
    auto story = [] (const std::vector<std::string>& log)
    {
        std::vector<std::string> s (log.begin(), log.begin() + (std::ptrdiff_t) std::min<size_t> (4, log.size()));
        const auto d = std::find (log.begin(), log.end(), "D"), e = std::find (log.begin(), log.end(), "E");
        s.push_back (d < e && e != log.end() ? "E after D" : "E not after D");
        for (const char* n : { "B", "D", "E" }) s.push_back (n + std::to_string (std::count (log.begin(), log.end(), n)));
        s.push_back (std::count (log.begin(), log.end(), "A") >= 4 && std::count (log.begin(), log.end(), "C") >= 4 ? "A and C called on" : "A and C stopped");
        return s;
    };
    // What no busy machine changes: A then C first, B never called, E once and after D.
    // (On CI's Mac, Builds 884 to 887, either side's later rounds were held up past D's
    // 130 ms now and then, so the rest of the order and the counts came out either way.)
    auto sure = [] (const std::vector<std::string>& log)
    {
        std::vector<std::string> s (log.begin(), log.begin() + (std::ptrdiff_t) std::min<size_t> (2, log.size()));
        const auto d = std::find (log.begin(), log.end(), "D"), e = std::find (log.begin(), log.end(), "E");
        s.push_back (d < e && e != log.end() ? "E after D" : "E not after D");
        for (const char* n : { "B", "E" }) s.push_back (n + std::to_string (std::count (log.begin(), log.end(), n)));
        return s;
    };
    // What JUCE's always gave, on every machine: A then C, E after D, B never, E once.
    const std::vector<std::string> juceSure { "A", "C", "E after D", "B0", "E1" };
    std::vector<std::string> jl, kl;
    for (int attempt = 0; attempt < 8; ++attempt)   // 8 tries for CI's busy Mac (Build 886: 3 weren't enough)
    {
        jl.clear(); kl.clear();
       #if KALIBRE_TESTS_ASK_JUCE
        { Noted<juce::Timer> a, b, c, d, e; script (a, b, c, d, e, jl); }
       #endif
        { Noted<kf::Timer> a, b, c, d, e; script (a, b, c, d, e, kl); }
       #if KALIBRE_TESTS_ASK_JUCE
        if (story (jl) == story (kl)) break;   // a busy machine can hold one side's message thread up
       #else
        if (sure (kl) == juceSure) break;
       #endif
    }
    CHECK_EQ (sure (kl), juceSure);
   #if KALIBRE_TESTS_ASK_JUCE
    if (story (jl) != story (kl)) std::printf ("    JUCE's %s\n", check::describe (jl, kl).c_str());
    CHECK_EQ (sure (kl), sure (jl));
    if (story (jl) != story (kl)) std::printf ("    a busy machine: the later rounds came in another order\n");
   #endif
    // The order on a quick machine; on a busy one (CI's Mac, Build 884) JUCE's own come in
    // another, and what's checked is that Kalibre's come in the same as JUCE's (above).
    const std::vector<std::string> quick { "A", "C", "C", "A", "E after D", "B0", "D2", "E1", "A and C called on" };
    // Not checked, only said: a busy machine holds either side's later rounds up, or both
    // alike (Build 887: JUCE's quick and Kalibre's held, all 8 tries; Build 888: both held
    // past D's 130 ms the same way), so the order past the first round is the machine's.
    if (story (kl) != quick) std::printf ("    Kalibre's later rounds held up: %s\n", check::describe (kl, jl).c_str());
}

TEST ("stage 6 (0199, layer 6): a timer started and stopped from another thread is called on the message thread, after its interval, as JUCE's")
{
    // A 1 ms ticker on each side, as in the app: JUCE's timer thread counts a new
    // timer down from its last wake, which may be up to 100 ms before, so with
    // nothing else running even JUCE's own first call can come early.
   #if KALIBRE_TESTS_ASK_JUCE
    Noted<juce::Timer> jTick, jt;
    jTick.startTimer (1);
   #endif
    Noted<kf::Timer> kTick, kt;
    kTick.startTimer (1);
    pump (30);
    double started = 0;
    kf::WaitableEvent go;
    std::thread other ([&]
    {
        started = nowMs();
       #if KALIBRE_TESTS_ASK_JUCE
        jt.startTimer (40);
       #endif
        kt.startTimer (40);
        go.signal();
    });
    go.wait (5000);
    const auto end = nowMs() + 250;
    while (nowMs() < end) pump (5);
    // Stopped from another thread: no call starts after.
    std::thread stopper ([&]
    {
       #if KALIBRE_TESTS_ASK_JUCE
        jt.stopTimer();
       #endif
        kt.stopTimer();
    });
    stopper.join();
    other.join();
    const auto kn = kt.calls.size();
   #if KALIBRE_TESTS_ASK_JUCE
    const auto jn = jt.calls.size();
   #endif
    pump (150);
    CHECK (! kt.calls.empty());
    // Kalibre's never early.
    if (! kt.calls.empty()) CHECK (kt.calls.front() - started >= 37);
    CHECK (kt.onMessageThread);
    CHECK_EQ (kt.calls.size(), kn);
    CHECK (! kt.isTimerRunning());
    // Each call 40 ms apart, near enough: 6 in 250 ms (fewer on a busy machine, never more).
    CHECK (kn >= 3 && kn <= 6);
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK (! jt.calls.empty());
    // JUCE's own can be early (it counts from its thread's last wake, which a busy machine
    // holds back: Build 889, CI's Mac), so it's only said.
    if (! jt.calls.empty() && jt.calls.front() - started < 37)
        std::printf ("    JUCE's own first call came early: %.0f ms\n", jt.calls.front() - started);
    CHECK (jt.onMessageThread);
    CHECK_EQ (jt.calls.size(), jn);
    CHECK (! jt.isTimerRunning());
    CHECK (std::abs ((int) jn - (int) kn) <= 1);
   #endif
}

TEST ("stage 6 (0199, layer 7): a timer started while the timer thread is held back is still never early (Build 897, CI's Mac)")
{
    // The timer thread held back, as a busy machine holds it: a ticker's call keeps the
    // message thread 120 ms. A 40 ms timer started 100 ms into that, from another thread,
    // still waits its 40 ms: the time the thread was held before it started doesn't count.
    // (JUCE's counts it, from its thread's last wake, so its own comes early: only said.)
   #if KALIBRE_TESTS_ASK_JUCE
    for (int kalibres = 0; kalibres < 2; ++kalibres)
   #else
    for (int kalibres = 1; kalibres < 2; ++kalibres)
   #endif
    {
        kf::WaitableEvent holding;
        Noted<kf::Timer> kHold;
       #if KALIBRE_TESTS_ASK_JUCE
        Noted<juce::Timer> jHold;
       #else
        Noted<kf::Timer> jHold;   // not started: JUCE's turn is only while JUCE is here
       #endif
        int held = 0;
        auto onHold = [&]
        {
            if (held++ > 0) return;
            holding.signal();
            std::this_thread::sleep_for (std::chrono::milliseconds (120));
        };
        kHold.onCall = onHold;
        jHold.onCall = onHold;
        if (kalibres == 1) kHold.startTimer (1); else jHold.startTimer (1);
        Noted<kf::Timer> kt;
       #if KALIBRE_TESTS_ASK_JUCE
        Noted<juce::Timer> jt;
       #else
        Noted<kf::Timer> jt;
       #endif
        double started = 0;
        std::thread other ([&]
        {
            holding.wait (5000);
            std::this_thread::sleep_for (std::chrono::milliseconds (100));
            started = nowMs();
            if (kalibres == 1) kt.startTimer (40); else jt.startTimer (40);
        });
        const auto end = nowMs() + 400;
        while (nowMs() < end) pump (5);
        other.join();
        kHold.stopTimer(); jHold.stopTimer(); kt.stopTimer(); jt.stopTimer();
        const auto& calls = kalibres == 1 ? kt.calls : jt.calls;
        CHECK (! calls.empty());
        if (calls.empty()) continue;
        const double after = calls.front() - started;
        std::printf ("    %s: its first call %.0f ms after it was started (40 asked)\n", kalibres == 1 ? "Kalibre's" : "JUCE's", after);
        if (kalibres == 1) CHECK (after >= 39.0);
    }
}

TEST ("stage 6 (0199, layer 6): a timer's interval is JUCE's for every rate and length asked, and a stopped timer says so")
{
    // Each rate and length asked, its interval and whether it runs: JUCE's kept
    // (leftovers/timer-intervals.txt), Kalibre's against them.
    auto story = [] (auto& t)
    {
        std::vector<std::string> said;
        for (int hz = -3; hz <= 2100; ++hz)
        {
            t.startTimerHz (hz);
            said.push_back (std::to_string (hz) + " a second: " + std::to_string (t.getTimerInterval()) + " " + std::to_string (t.isTimerRunning()));
        }
        for (int ms : { -100, -1, 0, 1, 2, 33, 1000, 60000, 1 << 30 })
        {
            t.startTimer (ms);
            said.push_back (std::to_string (ms) + " ms: " + std::to_string (t.getTimerInterval()) + " " + std::to_string (t.isTimerRunning()));
        }
        t.stopTimer();
        said.push_back ("stopped: " + std::to_string (t.getTimerInterval()) + " " + std::to_string (t.isTimerRunning()));
        return said;
    };
   #if KALIBRE_TESTS_ASK_JUCE
    {
        struct J final : public juce::Timer { void timerCallback() override {} } j;
        refs::keepText ("leftovers/timer-intervals.txt", refs::joined (story (j)));
    }
   #endif
    struct K final : public kf::Timer { void timerCallback() override {} } k;
    CHECK_EQ (refs::differingWords ("leftovers/timer-intervals.txt", story (k)), 0);
}

namespace
{
template <typename B, typename L>
std::vector<std::string> changeStory()
{
    std::vector<std::string> log;
    auto note = [&] (const char* s) { log.push_back (s); };
    struct Told final : public L
    {
        std::vector<std::string>* log = nullptr; std::string name;
        void changeListenerCallback (B*) override { log->push_back (name); }
    };
    B b;
    Told x, y;
    x.log = y.log = &log; x.name = "x"; y.name = "y";
    // Sent with nobody listening: nothing, even once someone listens.
    b.sendChangeMessage(); b.addChangeListener (&x); pump (20); note ("|");
    // Many sent: one call each.
    for (int i = 0; i < 50; ++i) b.sendChangeMessage();
    b.addChangeListener (&y); b.addChangeListener (&x);
    pump (20); note ("|");
    // Sent, then sent at once: once, now, not again later.
    b.sendChangeMessage(); b.sendSynchronousChangeMessage(); note ("now"); pump (20); note ("|");
    // Sent, then dispatched now: the same.
    b.sendChangeMessage(); b.dispatchPendingMessages(); note ("now"); pump (20); note ("|");
    // Dispatched with nothing waiting: nothing.
    b.dispatchPendingMessages(); pump (20); note ("|");
    // Sent, then the listener removed before it comes: not told.
    b.sendChangeMessage(); b.removeChangeListener (&x); pump (20); note ("|");
    // From 4 threads at once, 500 each, while the message thread runs: told at least
    // once, never more often than sent (what's between differs run to run, so it's
    // counted apart).
    std::vector<std::string> during;
    y.log = &during;
    std::atomic<int> sent { 0 };
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
        threads.emplace_back ([&] { for (int i = 0; i < 500; ++i) { b.sendChangeMessage(); ++sent; } });
    while (sent < 2000) pump (1);
    for (auto& t : threads) t.join();
    pump (30);
    y.log = &log;
    note (! during.empty() ? "told" : "never told");
    note (during.size() <= 2000 ? "no more than sent" : "more than sent");
    // None listening: nothing.
    b.removeAllChangeListeners();
    b.sendChangeMessage(); pump (20); note ("|");
    return log;
}
} // namespace

TEST ("stage 6 (0199, layer 6): change messages are folded into one call as JUCE's are: many sent, sent at once, dispatched now, from many threads")
{
    const auto k = changeStory<kf::ChangeBroadcaster, kf::ChangeListener>();
   #if KALIBRE_TESTS_ASK_JUCE
    const auto j = changeStory<juce::ChangeBroadcaster, juce::ChangeListener>();
    CHECK_EQ (k, j);
   #endif
    const std::vector<std::string> expected { "|", "x", "y", "|", "x", "y", "now", "|", "x", "y", "now", "|", "|", "y", "|", "told", "no more than sent", "|" };
    CHECK_EQ (k, expected);
}

namespace
{
template <typename Base>
struct Updated final : public Base
{
    std::vector<std::string>* log = nullptr;
    std::function<void()> during;
    bool onMessageThread = true;
    void handleAsyncUpdate() override
    {
        log->push_back ("update");
        onMessageThread = onMessageThread && kf::messages::isThisTheMessageThread();
        if (auto d = std::exchange (during, nullptr)) d();
    }
};

template <typename Base>
std::vector<std::string> updateStory()
{
    std::vector<std::string> log;
    auto note = [&] (const std::string& s) { log.push_back (s); };
    auto pending = [&] (Updated<Base>& u) { note (u.isUpdatePending() ? "pending" : "not pending"); };
    Updated<Base> u;
    u.log = &log;
    // Nothing asked: handled now does nothing.
    u.handleUpdateNowIfNeeded(); pending (u); pump (20); note ("|");
    // Asked three times, handled now: once, now; not again.
    u.triggerAsyncUpdate(); u.triggerAsyncUpdate(); u.triggerAsyncUpdate(); pending (u);
    u.handleUpdateNowIfNeeded(); note ("now"); pending (u); pump (20); note ("|");
    // Asked, cancelled: never; asked again: once.
    u.triggerAsyncUpdate(); u.cancelPendingUpdate(); pending (u); pump (20); note ("|");
    u.triggerAsyncUpdate(); pump (20); note ("|");
    // Cancelled, asked again before its first message came: once, not twice.
    u.triggerAsyncUpdate(); u.cancelPendingUpdate(); u.triggerAsyncUpdate(); pump (20); note ("|");
    // Asked from another thread, handled now on the message thread: once.
    std::thread t ([&] { u.triggerAsyncUpdate(); });
    t.join();
    pending (u); u.handleUpdateNowIfNeeded(); note ("now"); pump (20); note ("|");
    // Asked again while it's being handled: once more, later.
    u.during = [&] { u.triggerAsyncUpdate(); note ("asked during"); };
    u.triggerAsyncUpdate(); pump (20); note ("|");
    // Cancelled inside its own call: what it asked for during it is dropped.
    u.during = [&] { u.triggerAsyncUpdate(); u.cancelPendingUpdate(); note ("cancelled during"); };
    u.triggerAsyncUpdate(); pump (20); note ("|");
    // Gone while asked for: never called.
    {
        Updated<Base> gone;
        gone.log = &log;
        gone.triggerAsyncUpdate();
    }
    pump (20); note ("|");
    note (u.onMessageThread ? "on the message thread" : "elsewhere");
    return log;
}
} // namespace

TEST ("stage 6 (0199, layer 6): an async update handled now, cancelled, asked for during its call and from another thread, as JUCE's")
{
    const auto k = updateStory<kf::AsyncUpdater>();
   #if KALIBRE_TESTS_ASK_JUCE
    const auto j = updateStory<juce::AsyncUpdater>();
    CHECK_EQ (k, j);
   #endif
    const std::vector<std::string> expected { "not pending", "|", "pending", "update", "now", "not pending", "|", "not pending", "|", "update", "|",
                                              "update", "|", "pending", "update", "now", "|", "update", "asked during", "update", "|",
                                              "update", "cancelled during", "|", "|", "on the message thread" };
    CHECK_EQ (k, expected);
}

TEST ("stage 6 (0199, layer 6): Kalibre's timers, change messages and async updates are its own, none of them JUCE's")
{
    using namespace kal;
    std::vector<std::string> juces;
    auto own = [&] (const char* name, bool isKf, bool isJuce) { if (! isKf || isJuce) juces.push_back (name); };
    own ("Controller's changes", std::is_base_of_v<kf::ChangeBroadcaster, Controller>, KAL_IS_JUCES (ChangeBroadcaster, Controller));
    own ("Controller's timer", std::is_base_of_v<kf::Timer, Controller>, KAL_IS_JUCES (Timer, Controller));
    own ("BattlePass", std::is_base_of_v<kf::Timer, BattlePass>, KAL_IS_JUCES (Timer, BattlePass));
    own ("Surfaces", std::is_base_of_v<kf::Timer, Surfaces>, KAL_IS_JUCES (Timer, Surfaces));
    own ("ReaperScript", std::is_base_of_v<kf::Timer, ReaperScript>, KAL_IS_JUCES (Timer, ReaperScript));
    own ("the picture taker", std::is_base_of_v<kf::Timer, pictures::Taker>, KAL_IS_JUCES (Timer, pictures::Taker));
    own ("the pictures' changes", std::is_base_of_v<kf::ChangeBroadcaster, std::remove_reference_t<decltype (pictures::changes())>>,
                                  KAL_IS_JUCES (ChangeBroadcaster, std::remove_reference_t<decltype (pictures::changes())>));
    own ("DeviceRack's timer", std::is_base_of_v<kf::Timer, DeviceRack>, KAL_IS_JUCES (Timer, DeviceRack));
    own ("LibraryScanner", std::is_base_of_v<kf::AsyncUpdater, LibraryScanner>, KAL_IS_JUCES (AsyncUpdater, LibraryScanner));
    own ("AudioCache", std::is_base_of_v<kf::AsyncUpdater, AudioCache>, KAL_IS_JUCES (AsyncUpdater, AudioCache));
    own ("PluginApart", std::is_base_of_v<kf::AsyncUpdater, PluginApart>, KAL_IS_JUCES (AsyncUpdater, PluginApart));
    own ("StereoSplitProcessor", std::is_base_of_v<kf::AsyncUpdater, StereoSplitProcessor>, KAL_IS_JUCES (AsyncUpdater, StereoSplitProcessor));
    // Who listens to the controller.
    own ("Arrange", std::is_base_of_v<kf::ChangeListener, Arrange>, KAL_IS_JUCES (ChangeListener, Arrange));
    own ("Browser", std::is_base_of_v<kf::ChangeListener, Browser>, KAL_IS_JUCES (ChangeListener, Browser));
    own ("LowerZone", std::is_base_of_v<kf::ChangeListener, LowerZone>, KAL_IS_JUCES (ChangeListener, LowerZone));
    own ("MainView", std::is_base_of_v<kf::ChangeListener, MainView>, KAL_IS_JUCES (ChangeListener, MainView));
    own ("Mixer", std::is_base_of_v<kf::ChangeListener, Mixer>, KAL_IS_JUCES (ChangeListener, Mixer));
    own ("PianoRoll", std::is_base_of_v<kf::ChangeListener, PianoRoll>, KAL_IS_JUCES (ChangeListener, PianoRoll));
    own ("PluginManagerView", std::is_base_of_v<kf::ChangeListener, PluginManagerView>, KAL_IS_JUCES (ChangeListener, PluginManagerView));
    own ("SampleEditor", std::is_base_of_v<kf::ChangeListener, SampleEditor>, KAL_IS_JUCES (ChangeListener, SampleEditor));
    own ("TopBar", std::is_base_of_v<kf::ChangeListener, TopBar>, KAL_IS_JUCES (ChangeListener, TopBar));
    if (! juces.empty()) std::printf ("    still JUCE's: %s\n", check::describe (juces, std::vector<std::string>()).c_str());
    CHECK (juces.empty());

    // The controller's change messages, as its views hear them: many folded into one.
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    [&] (auto& controller)
    {
        if constexpr (std::is_base_of_v<kf::ChangeBroadcaster, std::decay_t<decltype (controller)>>)
        {
            struct Told final : kf::ChangeListener { int n = 0; void changeListenerCallback (kf::ChangeBroadcaster*) override { ++n; } } told;
            controller.addChangeListener (&told);
            pump (50);
            told.n = 0;
            for (int i = 0; i < 10; ++i) controller.viewChanged();
            pump (50);
            CHECK_EQ (told.n, 1);
            controller.removeChangeListener (&told);
        }
    } (c);
}

//==============================================================================
// Settings files (piece 6's second part). Since piece 8 of layer 7, JUCE's PropertiesFile
// is asked only while JUCE is here: what it wrote and read is kept, and Kalibre's own
// PropertiesFile is held to that on every system.
namespace
{
kf::File settingsScratch()
{
    auto f = kf::folders::support().getChildFile ("leftovers settings");
    f.createDirectory();
    return f;
}

std::string bytesOf (const kf::File& f)
{
    std::string bytes;
    f.loadFileAsData (bytes);
    return bytes;
}

// A file's bytes as words on one line (its line ends shown).
std::string wordsOf (const std::string& bytes)
{
    std::string s;
    for (const char c : bytes)
        s += c == '\n' ? std::string ("\\n") : c == '\r' ? std::string ("\\r") : c == '\\' ? std::string ("\\\\") : std::string (1, c);
    return s;
}

// Text as UTF-16, little-endian, with its mark first.
std::string utf16 (const char16_t* t)
{
    std::string s ("\xff\xfe", 2);
    for (; *t != 0; ++t) { s += (char) (*t & 0xff); s += (char) (*t >> 8); }
    return s;
}

kf::PropertiesFile::Options kfOptions (int msBeforeSaving)
{
    kf::PropertiesFile::Options o;
    o.millisecondsBeforeSaving = msBeforeSaving;
    return o;
}
std::unique_ptr<kf::PropertiesFile> ownSettings (const kf::File& f, int msBeforeSaving)
{
    return std::make_unique<kf::PropertiesFile> (f, kfOptions (msBeforeSaving));
}

// Text made by chance: letters, the XML's own marks, controls, accents, other scripts.
std::string chanceText (std::mt19937& rng, int most)
{
    static const std::vector<std::string> bits { "a", "b", "Z", "0", "7", " ", "_", "-", ".", "|", "&", "<", ">", "\"", "'", "=", "/",
                                                 "\n", "\t", "\r", "\x01", "\xc3\xa9", "\xe2\x80\xa6", "\xf0\x9f\x8e\xb9", "\xe6\xbc\xa2", "lowerHeight" };
    std::string s;
    const int n = kal::testing::Uniform<int> (0, most) (rng);
    for (int i = 0; i < n; ++i) s += bits[kal::testing::Uniform<size_t> (0, bits.size() - 1) (rng)];
    return s;
}

// Values that look like XML, and some that nearly do.
const std::vector<std::string>& xmlish()
{
    static const std::vector<std::string> v { "<a/>", "<a b=\"1\">x</a>", " <a/>", "<a>", "<a/>tail", "<?xml version=\"1.0\"?><r q=\"2\"/>",
                                              "<!-- c --><r/>", "<a/><b/>", "text<a/>", "<a>&amp;&lt;</a>", "<1/>", "<a  b = '3' />", "<a><b><c/></b></a>",
                                              "<a>\n  <b/>\n</a>", "<PROPERTIES/>", "<VALUE name=\"x\" val=\"y\"/>" };
    return v;
}

// A change made by chance: values of each kind JUCE's var writes, set, emptied or removed.
struct Change
{
    enum Kind { whole, yesNo, decimal, words, empty, removed } kind = whole;
    std::string name, text;
    int number = 0;
    bool yes = false;
    double value = 0;
};

std::vector<Change> changesByChance (std::mt19937& rng, std::vector<std::string>& names)
{
    std::vector<Change> changes;
    const int steps = kal::testing::Uniform<int> (1, 30) (rng);
    for (int i = 0; i < steps; ++i)
    {
        if (names.empty() || kal::testing::Uniform<int> (0, 3) (rng) == 0)
        {
            auto n = chanceText (rng, 6);
            if (n.empty()) n = "k";
            names.push_back (n);
        }
        Change c;
        c.name = names[kal::testing::Uniform<size_t> (0, names.size() - 1) (rng)];
        switch (kal::testing::Uniform<int> (0, 8) (rng))
        {
            case 0: c.number = kal::testing::Uniform<int> (-100000, 100000) (rng); break;
            case 1: c.number = (int) rng(); break;
            case 2: c.kind = Change::yesNo; c.yes = rng() % 2 == 0; break;
            case 3:
            {
                // Each drawn a step of its own (the order a list's draws come in is the compiler's).
                const double a = kal::testing::Uniform<double> (-10, 10) (rng);
                const double b = (double) (int) (rng() % 1000);
                const double small = kal::testing::Uniform<double> (0, 1) (rng) * 1.0e-7;
                const double big = kal::testing::Uniform<double> (1.0e6, 1.0e15) (rng);
                const double kinds[] { a, b, small, big, 0.1, 1.0 / 3.0, -0.0, 1.25, 1.0e300, 4.9e-324 };
                c.kind = Change::decimal;
                c.value = kinds[rng() % std::size (kinds)];
                break;
            }
            case 4: case 5: c.kind = Change::words; c.text = chanceText (rng, 12); break;
            case 6: c.kind = Change::words; c.text = xmlish()[rng() % xmlish().size()]; break;
            case 7: c.kind = Change::empty; break;
            case 8: c.kind = Change::removed; break;
        }
        changes.push_back (c);
    }
    return changes;
}

void make (kf::PropertiesFile& p, const std::vector<Change>& changes)
{
    for (auto& c : changes)
    {
        const kf::String n (c.name);
        switch (c.kind)
        {
            case Change::whole: p.setValue (n, c.number); break;
            case Change::yesNo: p.setValue (n, c.yes); break;
            case Change::decimal: p.setValue (n, c.value); break;
            case Change::words: p.setValue (n, kf::String (c.text)); break;
            case Change::empty: p.setValue (n, kf::String()); break;
            case Change::removed: p.removeValue (n); break;
        }
    }
}

std::vector<std::string> pairsOf (const kf::PropertiesFile& p)
{
    std::vector<std::string> out;
    for (size_t i = 0; i < p.getAllKeys().size(); ++i)
        out.push_back (p.getAllKeys()[i].toStdString() + " = " + p.getAllValues()[i].toStdString());
    return out;
}

// Each name read as a number, a bool and a double, as Kalibre reads them.
std::vector<std::string> readingsOf (const kf::PropertiesFile& p)
{
    std::vector<std::string> out;
    for (auto& k : p.getAllKeys())
    {
        const double d = p.getDoubleValue (k, -1.5);
        out.push_back (std::to_string (p.getIntValue (k, -7)) + (p.getBoolValue (k, true) ? " yes " : " no ") + kf::String (d, 17).toStdString()
                       + (p.containsKey (k) ? "" : " missing"));
    }
    return out;
}
std::vector<std::string> keysOf (const kf::PropertiesFile& p)
{
    std::vector<std::string> out;
    for (auto& k : p.getAllKeys()) out.push_back (k.toStdString());
    return out;
}
std::string valueOf (const kf::PropertiesFile& p, const std::string& key) { return p.getValue (kf::String (key)).toStdString(); }
void setText (kf::PropertiesFile& p, const std::string& key, const std::string& v) { p.setValue (kf::String (key), kf::String (v)); }
int intOf (const kf::PropertiesFile& p, const std::string& key, int d) { return p.getIntValue (kf::String (key), d); }

#if KALIBRE_TESTS_ASK_JUCE
juce::PropertiesFile::Options juceOptions (int msBeforeSaving)
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Kalibre";
    o.millisecondsBeforeSaving = msBeforeSaving;
    return o;
}
std::unique_ptr<juce::PropertiesFile> juceSettings (const kf::File& f, int msBeforeSaving)
{
    return std::make_unique<juce::PropertiesFile> (kal::toJuce (f), juceOptions (msBeforeSaving));
}
void make (juce::PropertiesFile& p, const std::vector<Change>& changes)
{
    for (auto& c : changes)
    {
        const juce::String n = juce::String::fromUTF8 (c.name.c_str());
        switch (c.kind)
        {
            case Change::whole: p.setValue (n, c.number); break;
            case Change::yesNo: p.setValue (n, c.yes); break;
            case Change::decimal: p.setValue (n, c.value); break;
            case Change::words: p.setValue (n, juce::String::fromUTF8 (c.text.c_str())); break;
            case Change::empty: p.setValue (n, juce::String()); break;
            case Change::removed: p.removeValue (n); break;
        }
    }
}
std::vector<std::string> pairsOf (juce::PropertiesFile& p)
{
    std::vector<std::string> out;
    auto& all = p.getAllProperties();
    for (int i = 0; i < all.size(); ++i)
        out.push_back (all.getAllKeys()[i].toStdString() + " = " + all.getAllValues()[i].toStdString());
    return out;
}
std::vector<std::string> readingsOf (juce::PropertiesFile& p)
{
    std::vector<std::string> out;
    for (auto& k : p.getAllProperties().getAllKeys())
    {
        const double d = p.getDoubleValue (k, -1.5);
        out.push_back (std::to_string (p.getIntValue (k, -7)) + (p.getBoolValue (k, true) ? " yes " : " no ") + juce::String (d, 17).toStdString()
                       + (p.containsKey (k) ? "" : " missing"));
    }
    return out;
}
std::vector<std::string> keysOf (juce::PropertiesFile& p)
{
    std::vector<std::string> out;
    for (auto& k : p.getAllProperties().getAllKeys()) out.push_back (k.toStdString());
    return out;
}
std::string valueOf (juce::PropertiesFile& p, const std::string& key) { return p.getValue (juce::String::fromUTF8 (key.c_str())).toStdString(); }
void setText (juce::PropertiesFile& p, const std::string& key, const std::string& v) { p.setValue (juce::String::fromUTF8 (key.c_str()), juce::String::fromUTF8 (v.c_str())); }
int intOf (juce::PropertiesFile& p, const std::string& key, int d) { return p.getIntValue (juce::String::fromUTF8 (key.c_str()), d); }
#endif

// The whole of a round, one side's: the values as set, needing to be saved, saved, the
// file's bytes, changed again and saved over, then read back: the same names, values and
// readings, a name never set. A line each.
template <typename Open>
std::vector<std::string> settingsRound (Open open, const kf::File& file, const std::vector<Change>& first, const std::vector<Change>& second)
{
    std::vector<std::string> out;
    auto say = [&] (const std::string& what, const std::string& s) { out.push_back (what + ": " + s); };
    file.deleteFile();
    {
        auto p = open (file, -1);
        make (*p, first);
        say ("as set", refs::joined (pairsOf (*p)).toStdString());
        say ("to save", std::to_string (p->needsToBeSaved()));
        say ("saved", std::to_string (p->save()));
        say ("bytes", bytesOf (file));
        say ("nothing left to save", std::to_string (! p->needsToBeSaved()));
        make (*p, second);
        p->saveIfNeeded();
        say ("bytes again", bytesOf (file));
    }
    auto back = open (file, -1);
    say ("read back", refs::joined (pairsOf (*back)).toStdString());
    say ("readings", refs::joined (readingsOf (*back)).toStdString());
    say ("valid", std::to_string (back->isValidFile()));
    say ("never set", std::to_string (intOf (*back, "never set", 41)) + " " + valueOf (*back, "never set"));
    return out;
}

// A spoilt or odd file read: valid, the names and values, the readings; changed and saved
// through a fresh file: its bytes.
template <typename Open>
std::vector<std::string> oddFile (Open open, const kf::File& f, const kf::File& saved)
{
    std::vector<std::string> out;
    auto p = open (f, -1);
    out.push_back ("valid " + std::to_string (p->isValidFile()));
    out.push_back ("pairs " + wordsOf (refs::joined (pairsOf (*p)).toStdString()));
    out.push_back ("readings " + wordsOf (refs::joined (readingsOf (*p)).toStdString()));
    p->setValue ("after", 1);
    saved.deleteFile();
    {
        auto s = open (saved, -1);
        for (auto& key : keysOf (*p)) setText (*s, key, valueOf (*p, key));
        s->save();
    }
    out.push_back ("saved " + wordsOf (bytesOf (saved)));
    saved.deleteFile();
    return out;
}

template <typename Open, typename Told>
std::vector<std::string> timedSaving (Open open, Told& told, const kf::File& file)
{
    std::vector<std::string> out;
    auto say = [&] (const std::string& s) { out.push_back (s); };
    file.deleteFile();
    {
        auto p = open (file, 3000);
        p->addChangeListener (&told);
        const auto start = nowMs();
        p->setValue ("lowerHeight", 300);
        p->setValue ("textSize", 1.25);
        while (nowMs() < start + 2500) pump (20);
        say ("after 2.5 s: there " + std::to_string (file.existsAsFile()));
        while (nowMs() < start + 3700) pump (20);
        say ("after 3.7 s: there " + std::to_string (file.existsAsFile()) + ", " + wordsOf (bytesOf (file)));
        say ("told " + std::to_string (told.n));   // the changes told, folded into one
        // Set to what it was: no change, nothing to save.
        p->setValue ("lowerHeight", 300);
        say ("set to what it was: to save " + std::to_string (p->needsToBeSaved()));
        // Changed and saved when asked: at once.
        p->setValue ("lowerHeight", 310);
        say ("changed: to save " + std::to_string (p->needsToBeSaved()));
        p->saveIfNeeded();
        say ("saved when asked: " + wordsOf (bytesOf (file)));
        // Changed, then gone before its time: saved as it goes.
        p->setValue ("browser", true);
        p->removeChangeListener (&told);
    }
    say ("gone: " + wordsOf (bytesOf (file)));
    // Saved at once (0), and never by itself (-1).
    file.deleteFile();
    {
        auto p = open (file, 0);
        p->setValue ("a", 1);
        say ("at once: there " + std::to_string (file.existsAsFile()) + ", " + wordsOf (bytesOf (file)));
    }
    file.deleteFile();
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 6): a settings file Kalibre writes is JUCE's PropertiesFile's to the byte, and each reads the other's, on settings made by chance")
{
    const auto folder = settingsScratch();
    std::mt19937 rng (6199);
    std::vector<std::string> ours, juces;
    int differ = 0, rounds = 0;
    for (int round = 0; round < 300; ++round, ++rounds)
    {
        std::vector<std::string> names;
        const auto first = changesByChance (rng, names);
        const auto second = changesByChance (rng, names);
        const auto kFile = folder.getChildFile ("kalibre " + kf::String (round) + ".settings");
        for (auto& l : settingsRound (ownSettings, kFile, first, second)) ours.push_back (std::to_string (round) + " " + l);
       #if KALIBRE_TESTS_ASK_JUCE
        const auto jFile = folder.getChildFile ("juce " + kf::String (round) + ".settings");
        for (auto& l : settingsRound (juceSettings, jFile, first, second)) juces.push_back (std::to_string (round) + " " + l);
        // Each read by the other: JUCE's reading of Kalibre's file, Kalibre's of JUCE's.
        auto jOfKf = juceSettings (kFile, -1);
        auto kOfJ = ownSettings (jFile, -1);
        auto jOfJ = juceSettings (jFile, -1);
        if (pairsOf (*jOfKf) != pairsOf (*jOfJ) || pairsOf (*kOfJ) != pairsOf (*jOfJ) || readingsOf (*kOfJ) != readingsOf (*jOfJ) || ! jOfKf->isValidFile())
            if (++differ <= 6) std::printf ("    round %d: read by the other, %s\n", round, check::describe (pairsOf (*kOfJ), pairsOf (*jOfJ)).substr (0, 600).c_str());
        jFile.deleteFile();
       #endif
        kFile.deleteFile();
    }
    // A file per system (Build 910: Linux's JUCE answered a few rounds otherwise than the Mac's).
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepOnThisSystem ("leftovers/settings-files", juces);
   #endif
    const int apart = refs::differingOnThisSystem ("leftovers/settings-files", ours, juces);
    std::printf ("    leftovers/settings-files: %d of %zu apart from JUCE's\n", apart, ours.size());
    CHECK_EQ (rounds, 300);
    CHECK_EQ (apart, 0);
    CHECK_EQ (differ, 0);
    folder.deleteRecursively();
}

TEST ("stage 6 (0199, layer 6): a settings file that won't read is empty as JUCE's is; odd ones (twice the same name, an element, no name, another encoding) read as JUCE's")
{
    const auto folder = settingsScratch();
    const std::string header = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n\r\n";
    const std::vector<std::string> files {
        "", "x", "garbage, not XML", "<PROPERTIES>", "<OTHER/>", "<properties><VALUE name=\"a\" val=\"1\"/></properties>",
        header + "<PROPERTIES>\r\n  <VALUE val=\"no name\"/>\r\n  <VALUE name=\"\" val=\"empty name\"/>\r\n</PROPERTIES>\r\n",
        header + "<PROPERTIES><VALUE name=\"a\" val=\"1\"/><VALUE name=\"b\" val=\"x\"/><VALUE name=\"a\" val=\"2\"/></PROPERTIES>",
        header + "<PROPERTIES><VALUE name=\"x\"><map  q = '1'><e/></map></VALUE><VALUE name=\"t\">some text</VALUE><VALUE name=\"both\" val=\"v\"><c/></VALUE></PROPERTIES>",
        header + "<PROPERTIES><OTHER name=\"o\" val=\"1\"/><VALUE name=\"A\" val=\"upper\"/><VALUE name=\"a\" val=\"lower\"/><VALUE name=\"n\" val=\" 12abc\"/><VALUE name=\"d\" val=\"1.5e3\"/><VALUE name=\"b\" val=\"true\"/></PROPERTIES>",
        "\xef\xbb\xbf" + header + "<PROPERTIES><VALUE name=\"bom\" val=\"\xc3\xa9\"/></PROPERTIES>",
        utf16 (u"<PROPERTIES><VALUE name=\"u\" val=\"\u00e9\u6f22\"/></PROPERTIES>"),
        header + "<PROPERTIES><VALUE name=\"amp\" val=\"&amp;&lt;&#233;&#x1F3B9;\"/></PROPERTIES>" };
    std::vector<std::string> ours, juces;
    int index = 0;
    const auto saved = folder.getChildFile ("odd saved.settings");
    for (const auto& bytes : files)
    {
        const auto f = folder.getChildFile ("odd " + kf::String (index++) + ".settings");
        // Written afresh for each side: each saves its change over it when it's done.
        f.replaceWithData (bytes.data(), bytes.size());
        for (auto& l : oddFile (ownSettings, f, saved)) ours.push_back (l);
       #if KALIBRE_TESTS_ASK_JUCE
        f.replaceWithData (bytes.data(), bytes.size());
        for (auto& l : oddFile (juceSettings, f, saved)) juces.push_back (l);
       #endif
    }
    // Not there at all: read, empty.
    const auto none = folder.getChildFile ("not there.settings");
    auto k = ownSettings (none, -1);
    ours.push_back ("not there: valid " + std::to_string (k->isValidFile()) + ", " + std::to_string (pairsOf (*k).size()) + " values");
   #if KALIBRE_TESTS_ASK_JUCE
    auto j = juceSettings (none, -1);
    juces.push_back ("not there: valid " + std::to_string (j->isValidFile()) + ", " + std::to_string (pairsOf (*j).size()) + " values");
    refs::keepText ("leftovers/odd-settings.txt", refs::joined (juces));
   #endif
    CHECK_EQ (refs::differingWords ("leftovers/odd-settings.txt", ours), 0);
    folder.deleteRecursively();
}

TEST ("stage 6 (0199, layer 6): a settings change is saved 3 seconds later as JUCE's is, when asked or as it goes; set to what it was, it isn't a change")
{
    const auto folder = settingsScratch();
    struct Told final : kf::ChangeListener { int n = 0; void changeListenerCallback (kf::ChangeBroadcaster*) override { ++n; } } told;
    const auto ours = timedSaving (ownSettings, told, folder.getChildFile ("timed kalibre.settings"));
   #if KALIBRE_TESTS_ASK_JUCE
    struct JTold final : juce::ChangeListener { int n = 0; void changeListenerCallback (juce::ChangeBroadcaster*) override { ++n; } } jtold;
    refs::keepText ("leftovers/timed-settings.txt", refs::joined (timedSaving (juceSettings, jtold, folder.getChildFile ("timed juce.settings"))));
   #endif
    CHECK_EQ (refs::differingWords ("leftovers/timed-settings.txt", ours), 0);
    CHECK (ours.size() > 6 && ours[6].find ("browser") != std::string::npos);
    folder.deleteRecursively();
}

TEST ("stage 6 (0199, layer 6): Kalibre's window reads an older Kalibre's settings file and writes one JUCE's PropertiesFile reads the same")
{
    using namespace kal;
    const auto file = kf::folders::settingsFile();
    CHECK (kf::folders::movedTo() != kf::File());   // never the musician's own
    if (kf::folders::movedTo() == kf::File()) return;
    const bool was = file.existsAsFile();
    const auto before = bytesOf (file);
    file.deleteFile();
    {
        // As an older Kalibre left it, with a name this one doesn't know: written by JUCE's
        // own once, now by Kalibre's PropertiesFile, which writes JUCE's bytes (above).
        auto old = ownSettings (file, -1);
        old->setValue ("fromAnOlderKalibre", "kept");
        old->setValue ("lowerHeight", 333);
        old->setValue ("lowerShown", false);
        old->setValue ("browserWidth", 280);
        old->setValue ("zeroCrossings", true);
        old->setValue ("cpuEverySeconds", 4);
        old->setValue ("arrangeGrid", (int) (PPQ / 2));
        old->setValue ("followPages", true);
        old->setValue ("pluginHeadingsShut", "02");
        old->setValue ("hiddenInTopBar", "Grid|Tap");
        old->setValue ("aMap", "<map  a = '1'/>");
        old->setValue ("textSize", (double) theme::scale());   // as they are: nothing else in the run changed
        old->setValue ("theme", theme::currentPalette());
        old->save();
    }
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        {
            testing::MainHeld w (c);
            CHECK_EQ (w->lowerHeight, 333);
            CHECK (! w->lowerShown);
            CHECK_EQ (w->browserWidth, 280);
            CHECK (c.zeroCrossings);
            CHECK_EQ (c.cpuEverySeconds, 4);
            CHECK_EQ ((int) c.arrangeGrid, (int) (PPQ / 2));
            CHECK (c.followPages);
            CHECK_EQ (kf::join (c.hiddenInTopBar, "|"), kf::String ("Grid|Tap"));
            w->lowerHeight = 350;
            c.cpuEverySeconds = 3;
        }
    }
    {
        auto back = ownSettings (file, -1);
        CHECK (back->isValidFile());
        CHECK_EQ (back->getAllKeys()[0], kf::String ("fromAnOlderKalibre"));   // kept, in its place
        CHECK_EQ (back->getValue ("fromAnOlderKalibre"), kf::String ("kept"));
        CHECK_EQ (back->getValue ("aMap"), kf::String ("<map a=\"1\"/>"));
        CHECK_EQ (back->getIntValue ("lowerHeight"), 350);
        CHECK_EQ (back->getBoolValue ("lowerShown", true), false);
        CHECK_EQ (back->getIntValue ("browserWidth"), 280);
        CHECK_EQ (back->getBoolValue ("zeroCrossings"), true);
        CHECK_EQ (back->getIntValue ("cpuEverySeconds"), 3);
        CHECK_EQ (back->getValue ("pluginHeadingsShut"), kf::String ("02"));
        CHECK_EQ (back->getValue ("hiddenInTopBar"), kf::String ("Grid|Tap"));
        CHECK_EQ (back->getDoubleValue ("textSize"), (double) theme::scale());
        CHECK_EQ (back->getIntValue ("theme", -1), theme::currentPalette());
       #if KALIBRE_TESTS_ASK_JUCE
        // And JUCE's own reading of it is Kalibre's.
        auto juces = juceSettings (file, -1);
        CHECK (juces->isValidFile());
        CHECK_EQ (pairsOf (*back), pairsOf (*juces));
       #endif
    }
    file.deleteFile();
    if (was) file.replaceWithData (before.data(), before.size());
}

//==============================================================================
// The Video tab's film (piece 6's third part): the Mac's own, against JUCE's VideoComponent;
// Windows' own since layer 7, piece 6 (its film an AVI, which DirectShow and Media Foundation both read).
#if KF_MAC || KF_WINDOWS
namespace kaltest
{
bool makeTestFilm (const std::string& path, int seconds, int framesPerSecond, int width, int height, const std::vector<uint32_t>& colours);
}

namespace
{
// Three seconds, ten frames a second, 160 by 90: red, then green, then blue.
kf::File testFilm()
{
   #if KF_MAC
    const auto f = kf::folders::support().getChildFile ("leftovers film").getChildFile ("Three colours.mov");
   #else
    const auto f = kf::folders::support().getChildFile ("leftovers film").getChildFile ("Three colours.avi");
   #endif
    if (! f.existsAsFile())
    {
        f.getParentDirectory().createDirectory();
        CHECK (kaltest::makeTestFilm (f.getFullPathName().toStdString(), 3, 10, 160, 90, { 0xffe01010, 0xff10e010, 0xff1010e0 }));
    }
    return f;
}

// Which of red, green and blue is strongest: what the frame is.
char strongest (uint32_t argb)
{
    const int r = (argb >> 16) & 255, g = (argb >> 8) & 255, b = argb & 255;
    return r > g && r > b ? 'r' : g > r && g > b ? 'g' : b > r && b > g ? 'b' : '?';
}

template <typename Done>
bool waitFor (Done done, int ms)
{
    const auto end = nowMs() + ms;
    while (! done() && nowMs() < end) pump (10);
    return done();
}

char colourAt (kf::ui::Video& v, double seconds)
{
    v.setPosition (seconds);
    std::optional<uint32_t> c;
    waitFor ([&] { if (std::abs (v.getPosition() - seconds) < 0.01) c = v.colourShown(); return c.has_value() && std::abs (v.getPosition() - seconds) < 0.01; }, 3000);
    // A frame decoded after the seek: wait a little more for the one at this place.
    pump (100);
    if (auto again = v.colourShown()) c = again;
    return c ? strongest (*c) : '-';
}
} // namespace

TEST ("stage 6 (0199, layer 6): a film on the Mac and Windows, as JUCE's: length, size, seeks, play, its end")
{
    // JUCE's VideoComponent beside Kalibre's while JUCE is here; what it answered is kept a
    // file per system (leftovers/film-mac.txt, -windows: each system's own film player).
    const auto file = testFilm();
    kf::ui::Video mine;
    std::vector<std::string> ours, juces;
    auto say = [] (std::vector<std::string>& to, const char* format, auto... values)
    {
        char line[200];
        std::snprintf (line, sizeof (line), format, values...);
        to.push_back (line);
    };
   #if KALIBRE_TESTS_ASK_JUCE
    juce::VideoComponent theirs (false);
    #if KF_WINDOWS
    // JUCE's DirectShow film is drawn in a child of its window's: it opens only on a
    // window ("Can't create window" otherwise), as the Video tab's always was.
    theirs.setBounds (0, 0, 160, 90);
    theirs.addToDesktop (0);
    #endif
    const auto theirsAt = [&] (double at) { return std::abs (theirs.getPlayPosition() - at) < 1.0e-3; };
   #else
    const auto theirsAt = [] (double) { return true; };
   #endif
    CHECK (kf::ui::Video::available());
    const auto r = mine.load (file);
    CHECK (r.wasOk());
    CHECK (mine.isOpen());
    say (ours, "loaded %d", (int) r.wasOk());
   #if KALIBRE_TESTS_ASK_JUCE
    say (juces, "loaded %d", (int) theirs.load (kal::toJuce (file)).wasOk());
    CHECK (theirs.isVideoOpen());
    CHECK (waitFor ([&] { return theirs.getVideoDuration() > 0 && ! theirs.getVideoNativeSize().isEmpty(); }, 5000));
    say (juces, "%.6f seconds, %d by %d", theirs.getVideoDuration(), theirs.getVideoNativeSize().getWidth(), theirs.getVideoNativeSize().getHeight());
   #endif
    CHECK (waitFor ([&] { return mine.getDuration() > 0 && ! mine.getNativeSize().isEmpty(); }, 5000));
    say (ours, "%.6f seconds, %d by %d", mine.getDuration(), (int) mine.getNativeSize().width, (int) mine.getNativeSize().height);
    CHECK (std::abs (mine.getDuration() - 3.0) < 1.0e-6);
    CHECK_EQ (mine.getNativeSize().width, 160);
    mine.setVolume (0.0f);
    CHECK_EQ (mine.getVolume(), 0.0f);
   #if ! KF_WINDOWS
    say (ours, "volume %g", (double) mine.getVolume());
   #endif
   #if KALIBRE_TESTS_ASK_JUCE
    theirs.setAudioVolume (0.0f);
    // JUCE's DirectShow film reads its volume without looking at the answer: a film with no
    // sound (this one) has none to give, and JUCE's is whatever was in its memory (185262,
    // Build 902). Kalibre's gives the volume it was set to (a difference kept, in 0199).
    #if ! KF_WINDOWS
    say (juces, "volume %g", (double) theirs.getAudioVolume());
    #endif
   #endif
    // Sought to a place, each lands on it, to the frame.
    for (const double at : { 1.5, 0.25, 2.75, 0.0, 2.05 })
    {
        mine.setPosition (at);
       #if KALIBRE_TESTS_ASK_JUCE
        theirs.setPlayPosition (at);
       #endif
        CHECK (waitFor ([&] { return std::abs (mine.getPosition() - at) < 1.0e-3 && theirsAt (at); }, 3000));
    }
    // The picture changes with the place: red, green, blue.
    const std::string colours { colourAt (mine, 0.5), colourAt (mine, 1.5), colourAt (mine, 2.5), colourAt (mine, 0.3) };
    CHECK_EQ (colours, std::string ("rgbr"));
    // Played and stopped: it moves on, as fast as the clock (a second a second), and stops.
    mine.setPosition (0.5);
   #if KALIBRE_TESTS_ASK_JUCE
    theirs.setPlayPosition (0.5);
   #endif
    waitFor ([&] { return std::abs (mine.getPosition() - 0.5) < 1.0e-3 && theirsAt (0.5); }, 3000);
    mine.play();
    CHECK (mine.isPlaying());
   #if KALIBRE_TESTS_ASK_JUCE
    theirs.play();
    CHECK (theirs.isPlaying());
    const auto theirsMoving = [&] { return theirs.getPlayPosition() > 0.55; };
   #else
    const auto theirsMoving = [] { return true; };
   #endif
    // Each moving (a busy Mac can take a while to start one).
    CHECK (waitFor ([&] { return mine.getPosition() > 0.55 && theirsMoving(); }, 3000));
    const double mineFrom = mine.getPosition(), from = nowMs();
   #if KALIBRE_TESTS_ASK_JUCE
    const double theirsFrom = theirs.getPlayPosition();
   #endif
    pump (400);
    const double took = (nowMs() - from) / 1000.0;
    const double speed = (mine.getPosition() - mineFrom) / took;
    CHECK (speed > 0.75 && speed < 1.25);
   #if KALIBRE_TESTS_ASK_JUCE
    const double theirSpeed = (theirs.getPlayPosition() - theirsFrom) / took;
    CHECK (std::abs (speed - theirSpeed) < 0.25);
    theirs.stop();
    say (juces, "stopped: playing %d", (int) theirs.isPlaying());
   #endif
    mine.stop();
    say (ours, "stopped: playing %d", (int) mine.isPlaying());
    // Played to its end: stopped and back at the start, as JUCE's.
    mine.setPosition (2.8);
   #if KALIBRE_TESTS_ASK_JUCE
    theirs.setPlayPosition (2.8);
   #endif
    waitFor ([&] { return std::abs (mine.getPosition() - 2.8) < 1.0e-3 && theirsAt (2.8); }, 3000);
    mine.play();
   #if KALIBRE_TESTS_ASK_JUCE
    theirs.play();
    const auto theirsDone = [&] { return ! theirs.isPlaying() && theirs.getPlayPosition() < 0.01; };
   #else
    const auto theirsDone = [] { return true; };
   #endif
    CHECK (waitFor ([&] { return ! mine.isPlaying() && mine.getPosition() < 0.01 && theirsDone(); }, 3000));
    say (ours, "at its end: playing %d, at %.6f", (int) mine.isPlaying(), mine.getPosition());
    // Closed: nothing open, length 0.
    mine.close();
    say (ours, "closed: open %d, %.6f seconds", (int) mine.isOpen(), mine.getDuration());
    // A file that isn't there opens as JUCE's does (the system says nothing yet), and has no length.
    const auto none = file.getSiblingFile ("not there.mov");
    say (ours, "not there: loaded %d", (int) mine.load (none).wasOk());
   #if KALIBRE_TESTS_ASK_JUCE
    say (juces, "at its end: playing %d, at %.6f", (int) theirs.isPlaying(), theirs.getPlayPosition());
    theirs.closeVideo();
    say (juces, "closed: open %d, %.6f seconds", (int) theirs.isVideoOpen(), theirs.getVideoDuration());
    say (juces, "not there: loaded %d", (int) theirs.load (kal::toJuce (none)).wasOk());
   #endif
    pump (300);
    say (ours, "not there: %.6f seconds", mine.getDuration());
   #if KALIBRE_TESTS_ASK_JUCE
    say (juces, "not there: %.6f seconds", theirs.getVideoDuration());
   #endif
    const auto kept = refs::juceWordsOnThisSystem ("leftovers/film", juces);
    if (ours != kept) std::printf ("    JUCE's %s\n", check::describe (ours, kept).c_str());
    CHECK_EQ (ours, kept);
}

TEST ("stage 6 (0199, layer 6): the Video tab's film: its shape, silent, at the cursor less its offset")
{
    using namespace kal;
    const auto file = testFilm();
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project.video.file = file.getFullPathName().toStdString();
    c.project.video.start = PPQ * 4;
    const double offset = c.project.tempo.secondsAt (c.project.video.start);
    VideoView v (c);
    v.setBounds (0, 0, 652, 412);
    v.setVisible (true);
    auto* film = v.film();
    CHECK (film != nullptr);
    if (film == nullptr) return;
    CHECK (film->isOpen());
    CHECK_EQ (film->getVolume(), 0.0f);
    CHECK (waitFor ([&] { return ! film->getNativeSize().isEmpty(); }, 5000));
    v.resized();
    // 16:9 inside the view less 6 at each edge, in the middle: 640 by 360, 26 down.
    const auto b = film->bounds();
    CHECK_EQ ((int) b.w, 640);
    CHECK_EQ ((int) b.h, 360);
    CHECK_EQ ((int) b.x, 6);
    CHECK_EQ ((int) b.y, 26);
    // Stopped, it shows the frame at the cursor, less the film's start.
    auto shownAt = [&] (double songSeconds)
    {
        c.cursor = c.project.tempo.tickAt (songSeconds);
        const double expected = kf::limit (0.0, film->getDuration(), c.project.tempo.secondsAt (c.cursor) - offset);
        waitFor ([&] { return std::abs (film->getPosition() - expected) < 0.02; }, 3000);
        return std::abs (film->getPosition() - expected) < 0.02 && ! film->isPlaying();
    };
    CHECK (shownAt (offset + 1.5));
    CHECK (shownAt (offset + 0.4));
    CHECK (shownAt (offset - 1.0));   // before it starts: its first frame
    CHECK (film->getPosition() < 0.02);
    CHECK (shownAt (offset + 10.0));  // after it ends: its last
    if (film->getPosition() <= 2.9)   // seen once, the layer 6 group on a busy Mac: say what it was
        std::printf ("    after its end: at %.3f s of %.3f s, %s\n", film->getPosition(), film->getDuration(),
                     film->isPlaying() ? "playing" : "stopped");
    CHECK (film->getPosition() > 2.9);
    // Hidden: stopped; the view gone, the film with it.
    v.setVisible (false);
    CHECK (! film->isPlaying());
}
#endif
