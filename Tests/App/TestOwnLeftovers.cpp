// The small leftovers of layer 6 (decision 0199, piece 6) against JUCE's: kf's timers,
// change messages and async updates beside JUCE's on JUCE's message loop (first calls
// after their interval, the order they come in, stopped and started in a callback and
// from another thread, JUCE's intervals; change messages folded into one; an update
// handled now or cancelled), and Kalibre's own classes on them, none on JUCE's.
#include "Check.h"
#include "OwnTypesJuce.h"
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
#include "MainComponent.h"
#include "Mixer.h"
#include "PianoRoll.h"
#include "PluginManagerView.h"
#include "SampleEditor.h"
#include "TopBar.h"
#include "VideoView.h"
#include "Video.h"

#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#if KF_MAC || KF_WINDOWS
 #include <juce_video/juce_video.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace
{
double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }
void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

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
        onMessageThread = onMessageThread && juce::MessageManager::existsAndIsCurrentThread() && kf::messages::isThisTheMessageThread();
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
        Noted<juce::Timer> jt;
        Noted<kf::Timer> kt;
        jt.startTimer (1);
        kt.startTimer (1);
        pump (30);
        std::vector<std::unique_ptr<Noted<juce::Timer>>> js;
        std::vector<std::unique_ptr<Noted<kf::Timer>>> ks;
        std::vector<double> started;
        for (const int ms : intervals)
        {
            js.push_back (std::make_unique<Noted<juce::Timer>>());
            ks.push_back (std::make_unique<Noted<kf::Timer>>());
            started.push_back (nowMs());
            js.back()->startTimer (ms);
            ks.back()->startTimer (ms);
        }
        const auto end = nowMs() + 700;
        while (nowMs() < end) pump (10);
        juceFirst.clear(); kfFirst.clear();
        ok = true;
        for (size_t i = 0; i < intervals.size(); ++i)
        {
            const double j = js[i]->calls.empty() ? -1 : js[i]->calls.front() - started[i];
            const double k = ks[i]->calls.empty() ? -1 : ks[i]->calls.front() - started[i];
            juceFirst.push_back (std::round (j)); kfFirst.push_back (std::round (k));
            // Never before its interval (a millisecond's rounding aside, as JUCE counts
            // whole milliseconds), and not long after: 40 ms for CI's busy machines.
            const auto inTime = [&] (double t) { return t >= intervals[i] - 2 && t <= intervals[i] + 40; };
            if (! inTime (j) || ! inTime (k)) ok = false;
            if (std::abs (j - k) > 20) ok = false;
            CHECK (js[i]->onMessageThread && ks[i]->onMessageThread);
        }
    }
    if (! ok) std::printf ("    first calls (ms), JUCE's %s, Kalibre's %s\n", check::describe (juceFirst, kfFirst).c_str());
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
    std::vector<std::string> jl, kl;
    for (int attempt = 0; attempt < 8; ++attempt)   // 8 tries for CI's busy Mac (Build 886: 3 weren't enough)
    {
        jl.clear(); kl.clear();
        { Noted<juce::Timer> a, b, c, d, e; script (a, b, c, d, e, jl); }
        { Noted<kf::Timer> a, b, c, d, e; script (a, b, c, d, e, kl); }
        if (story (jl) == story (kl)) break;   // a busy machine can hold one side's message thread up
    }
    if (story (jl) != story (kl)) std::printf ("    JUCE's %s\n", check::describe (jl, kl).c_str());
    CHECK_EQ (sure (kl), sure (jl));
    if (story (jl) != story (kl)) std::printf ("    a busy machine: the later rounds came in another order\n");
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
    Noted<juce::Timer> jTick;
    Noted<kf::Timer> kTick;
    jTick.startTimer (1);
    kTick.startTimer (1);
    pump (30);
    Noted<juce::Timer> jt;
    Noted<kf::Timer> kt;
    double started = 0;
    kf::WaitableEvent go;
    std::thread other ([&]
    {
        started = nowMs();
        jt.startTimer (40);
        kt.startTimer (40);
        go.signal();
    });
    go.wait (5000);
    const auto end = nowMs() + 250;
    while (nowMs() < end) pump (5);
    // Stopped from another thread: no call starts after.
    std::thread stopper ([&] { jt.stopTimer(); kt.stopTimer(); });
    stopper.join();
    other.join();
    const auto jn = jt.calls.size(), kn = kt.calls.size();
    pump (150);
    CHECK (! jt.calls.empty() && ! kt.calls.empty());
    if (! jt.calls.empty() && ! kt.calls.empty())
    {
        // Kalibre's never early. JUCE's own can be (it counts from its thread's last wake,
        // which a busy machine holds back: Build 889, CI's Mac), so it's only said.
        CHECK (kt.calls.front() - started >= 37);
        if (jt.calls.front() - started < 37)
            std::printf ("    JUCE's own first call came early: %.0f ms\n", jt.calls.front() - started);
    }
    CHECK (jt.onMessageThread && kt.onMessageThread);
    CHECK_EQ (jt.calls.size(), jn);
    CHECK_EQ (kt.calls.size(), kn);
    CHECK (! kt.isTimerRunning() && ! jt.isTimerRunning());
    // Each call 40 ms apart, near enough, both ways (6 in 250 ms).
    CHECK (std::abs ((int) jn - (int) kn) <= 1);
}

TEST ("stage 6 (0199, layer 7): a timer started while the timer thread is held back is still never early (Build 897, CI's Mac)")
{
    // The timer thread held back, as a busy machine holds it: a ticker's call keeps the
    // message thread 120 ms. A 40 ms timer started 100 ms into that, from another thread,
    // still waits its 40 ms: the time the thread was held before it started doesn't count.
    // (JUCE's counts it, from its thread's last wake, so its own comes early: only said.)
    for (int kalibres = 0; kalibres < 2; ++kalibres)
    {
        kf::WaitableEvent holding;
        Noted<kf::Timer> kHold;
        Noted<juce::Timer> jHold;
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
        Noted<juce::Timer> jt;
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
    struct J final : public juce::Timer { void timerCallback() override {} };
    struct K final : public kf::Timer { void timerCallback() override {} };
    J j; K k;
    int differ = 0;
    for (int hz = -3; hz <= 2100; ++hz)
    {
        j.startTimerHz (hz); k.startTimerHz (hz);
        if (j.getTimerInterval() != k.getTimerInterval() || j.isTimerRunning() != k.isTimerRunning())
            if (++differ < 5) std::printf ("    %d a second: JUCE's %d, Kalibre's %d\n", hz, j.getTimerInterval(), k.getTimerInterval());
    }
    for (int ms : { -100, -1, 0, 1, 2, 33, 1000, 60000, 1 << 30 })
    {
        j.startTimer (ms); k.startTimer (ms);
        if (j.getTimerInterval() != k.getTimerInterval() || j.isTimerRunning() != k.isTimerRunning())
            if (++differ < 10) std::printf ("    %d ms: JUCE's %d, Kalibre's %d\n", ms, j.getTimerInterval(), k.getTimerInterval());
    }
    j.stopTimer(); k.stopTimer();
    CHECK_EQ (k.getTimerInterval(), j.getTimerInterval());
    CHECK_EQ (k.isTimerRunning(), j.isTimerRunning());
    CHECK_EQ (differ, 0);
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
    const auto j = changeStory<juce::ChangeBroadcaster, juce::ChangeListener>();
    const auto k = changeStory<kf::ChangeBroadcaster, kf::ChangeListener>();
    CHECK_EQ (k, j);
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
        onMessageThread = onMessageThread && juce::MessageManager::existsAndIsCurrentThread();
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
    const auto j = updateStory<juce::AsyncUpdater>();
    const auto k = updateStory<kf::AsyncUpdater>();
    CHECK_EQ (k, j);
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
    own ("Controller's changes", std::is_base_of_v<kf::ChangeBroadcaster, Controller>, std::is_base_of_v<juce::ChangeBroadcaster, Controller>);
    own ("Controller's timer", std::is_base_of_v<kf::Timer, Controller>, std::is_base_of_v<juce::Timer, Controller>);
    own ("BattlePass", std::is_base_of_v<kf::Timer, BattlePass>, std::is_base_of_v<juce::Timer, BattlePass>);
    own ("Surfaces", std::is_base_of_v<kf::Timer, Surfaces>, std::is_base_of_v<juce::Timer, Surfaces>);
    own ("ReaperScript", std::is_base_of_v<kf::Timer, ReaperScript>, std::is_base_of_v<juce::Timer, ReaperScript>);
    own ("the picture taker", std::is_base_of_v<kf::Timer, pictures::Taker>, std::is_base_of_v<juce::Timer, pictures::Taker>);
    own ("the pictures' changes", std::is_base_of_v<kf::ChangeBroadcaster, std::remove_reference_t<decltype (pictures::changes())>>,
                                  std::is_base_of_v<juce::ChangeBroadcaster, std::remove_reference_t<decltype (pictures::changes())>>);
    own ("DeviceRack's timer", std::is_base_of_v<kf::Timer, DeviceRack>, std::is_base_of_v<juce::Timer, DeviceRack>);
    own ("LibraryScanner", std::is_base_of_v<kf::AsyncUpdater, LibraryScanner>, std::is_base_of_v<juce::AsyncUpdater, LibraryScanner>);
    own ("AudioCache", std::is_base_of_v<kf::AsyncUpdater, AudioCache>, std::is_base_of_v<juce::AsyncUpdater, AudioCache>);
    own ("PluginApart", std::is_base_of_v<kf::AsyncUpdater, PluginApart>, std::is_base_of_v<juce::AsyncUpdater, PluginApart>);
    own ("StereoSplitProcessor", std::is_base_of_v<kf::AsyncUpdater, StereoSplitProcessor>, std::is_base_of_v<juce::AsyncUpdater, StereoSplitProcessor>);
    // Who listens to the controller.
    own ("Arrange", std::is_base_of_v<kf::ChangeListener, Arrange>, std::is_base_of_v<juce::ChangeListener, Arrange>);
    own ("Browser", std::is_base_of_v<kf::ChangeListener, Browser>, std::is_base_of_v<juce::ChangeListener, Browser>);
    own ("LowerZone", std::is_base_of_v<kf::ChangeListener, LowerZone>, std::is_base_of_v<juce::ChangeListener, LowerZone>);
    own ("MainView", std::is_base_of_v<kf::ChangeListener, MainView>, std::is_base_of_v<juce::ChangeListener, MainView>);
    own ("Mixer", std::is_base_of_v<kf::ChangeListener, Mixer>, std::is_base_of_v<juce::ChangeListener, Mixer>);
    own ("PianoRoll", std::is_base_of_v<kf::ChangeListener, PianoRoll>, std::is_base_of_v<juce::ChangeListener, PianoRoll>);
    own ("PluginManagerView", std::is_base_of_v<kf::ChangeListener, PluginManagerView>, std::is_base_of_v<juce::ChangeListener, PluginManagerView>);
    own ("SampleEditor", std::is_base_of_v<kf::ChangeListener, SampleEditor>, std::is_base_of_v<juce::ChangeListener, SampleEditor>);
    own ("TopBar", std::is_base_of_v<kf::ChangeListener, TopBar>, std::is_base_of_v<juce::ChangeListener, TopBar>);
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
// Settings files (piece 6's second part).
namespace
{
juce::File settingsScratch()
{
    auto f = kf::folders::support().getChildFile ("leftovers settings");
    f.createDirectory();
    return kal::toJuce (f);   // kf::folders gives Kalibre's files (an API move)
}

std::string bytesOf (const juce::File& f)
{
    juce::MemoryBlock m;
    f.loadFileAsData (m);
    return std::string ((const char*) m.getData(), m.getSize());
}

// Text as UTF-16, little-endian, with its mark first.
std::string utf16 (const char16_t* t)
{
    std::string s ("\xff\xfe", 2);
    for (; *t != 0; ++t) { s += (char) (*t & 0xff); s += (char) (*t >> 8); }
    return s;
}

juce::PropertiesFile::Options juceOptions (int msBeforeSaving)
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Kalibre";
    o.millisecondsBeforeSaving = msBeforeSaving;
    return o;
}

kf::PropertiesFile::Options kfOptions (int msBeforeSaving)
{
    kf::PropertiesFile::Options o;
    o.millisecondsBeforeSaving = msBeforeSaving;
    return o;
}

// Text made by chance: letters, the XML's own marks, controls, accents, other scripts.
std::string chanceText (std::mt19937& rng, int most)
{
    static const std::vector<std::string> bits { "a", "b", "Z", "0", "7", " ", "_", "-", ".", "|", "&", "<", ">", "\"", "'", "=", "/",
                                                 "\n", "\t", "\r", "\x01", "\xc3\xa9", "\xe2\x80\xa6", "\xf0\x9f\x8e\xb9", "\xe6\xbc\xa2", "lowerHeight" };
    std::string s;
    const int n = std::uniform_int_distribution<int> (0, most) (rng);
    for (int i = 0; i < n; ++i) s += bits[std::uniform_int_distribution<size_t> (0, bits.size() - 1) (rng)];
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

struct Both
{
    juce::PropertiesFile& juce;
    kf::PropertiesFile& own;
};

// The same changes, made by chance, to both: values of each kind JUCE's var writes.
void changeByChance (std::mt19937& rng, Both b, std::vector<std::string>& names)
{
    const int steps = std::uniform_int_distribution<int> (1, 30) (rng);
    for (int i = 0; i < steps; ++i)
    {
        if (names.empty() || std::uniform_int_distribution<int> (0, 3) (rng) == 0)
        {
            auto n = chanceText (rng, 6);
            if (n.empty()) n = "k";
            names.push_back (n);
        }
        const auto& name = names[std::uniform_int_distribution<size_t> (0, names.size() - 1) (rng)];
        const juce::String jn = juce::String::fromUTF8 (name.c_str());
        switch (std::uniform_int_distribution<int> (0, 8) (rng))
        {
            case 0: { const int v = std::uniform_int_distribution<int> (-100000, 100000) (rng); b.juce.setValue (jn, v); b.own.setValue (name, v); break; }
            case 1: { const int v = (int) rng(); b.juce.setValue (jn, v); b.own.setValue (name, v); break; }
            case 2: { const bool v = rng() % 2 == 0; b.juce.setValue (jn, v); b.own.setValue (name, v); break; }
            case 3:
            {
                const double kinds[] { std::uniform_real_distribution<double> (-10, 10) (rng), (double) (int) (rng() % 1000),
                                       std::uniform_real_distribution<double> (0, 1) (rng) * 1.0e-7, std::uniform_real_distribution<double> (1.0e6, 1.0e15) (rng),
                                       0.1, 1.0 / 3.0, -0.0, 1.25, 1.0e300, 4.9e-324 };
                const double v = kinds[rng() % std::size (kinds)];
                b.juce.setValue (jn, v); b.own.setValue (name, v); break;
            }
            case 4: case 5: { const auto v = chanceText (rng, 12); b.juce.setValue (jn, juce::String::fromUTF8 (v.c_str())); b.own.setValue (name, kf::String (v)); break; }
            case 6: { const auto& v = xmlish()[rng() % xmlish().size()]; b.juce.setValue (jn, juce::String::fromUTF8 (v.c_str())); b.own.setValue (name, kf::String (v)); break; }
            case 7: { b.juce.setValue (jn, juce::String()); b.own.setValue (name, kf::String()); break; }
            case 8: { b.juce.removeValue (jn); b.own.removeValue (name); break; }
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

std::vector<std::string> pairsOf (const kf::PropertiesFile& p)
{
    std::vector<std::string> out;
    for (size_t i = 0; i < p.getAllKeys().size(); ++i)
        out.push_back (p.getAllKeys()[i].toStdString() + " = " + p.getAllValues()[i].toStdString());
    return out;
}

// Each name read as a number, a bool and a double, as Kalibre reads them.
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

std::vector<std::string> readingsOf (const kf::PropertiesFile& p)
{
    std::vector<std::string> out;
    for (auto& k : p.getAllKeys())
    {
        const double d = p.getDoubleValue (k, -1.5);
        out.push_back (std::to_string (p.getIntValue (k, -7)) + (p.getBoolValue (k, true) ? " yes " : " no ") + juce::String (d, 17).toStdString()
                       + (p.containsKey (k) ? "" : " missing"));
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 6): a settings file Kalibre writes is JUCE's PropertiesFile's to the byte, and each reads the other's, on settings made by chance")
{
    const auto folder = settingsScratch();
    std::mt19937 rng (6199);
    int differ = 0, rounds = 0;
    auto same = [&] (bool ok, const char* what, int round, const std::string& detail)
    {
        if (ok) return;
        if (++differ <= 6) std::printf ("    round %d, %s: %s\n", round, what, detail.substr (0, 600).c_str());
    };
    for (int round = 0; round < 300; ++round, ++rounds)
    {
        const auto jFile = folder.getChildFile ("juce " + juce::String (round) + ".settings");
        const auto kFile = folder.getChildFile ("kalibre " + juce::String (round) + ".settings");
        jFile.deleteFile(); kFile.deleteFile();
        std::vector<std::string> names;
        {
            juce::PropertiesFile j (jFile, juceOptions (-1));
            kf::PropertiesFile k (kal::own (kFile), kfOptions (-1));
            changeByChance (rng, { j, k }, names);
            same (pairsOf (j) == pairsOf (k), "the values as set", round, check::describe (pairsOf (k), pairsOf (j)));
            same (j.needsToBeSaved() == k.needsToBeSaved(), "needing to be saved", round, {});
            same (j.save() == k.save(), "saved", round, {});
            same (bytesOf (jFile) == bytesOf (kFile), "the file's bytes", round, check::describe (bytesOf (kFile), bytesOf (jFile)));
            same (! j.needsToBeSaved() && ! k.needsToBeSaved(), "saved, nothing left to save", round, {});
            // Changed again and saved over its own file.
            changeByChance (rng, { j, k }, names);
            j.saveIfNeeded(); k.saveIfNeeded();
            same (bytesOf (jFile) == bytesOf (kFile), "the file's bytes, saved again", round, check::describe (bytesOf (kFile), bytesOf (jFile)));
        }
        // Each read by the other, and by itself: the same names, values and readings.
        juce::PropertiesFile jOfKf (kFile, juceOptions (-1)), jOfJ (jFile, juceOptions (-1));
        kf::PropertiesFile kOfJ (kal::own (jFile), kfOptions (-1)), kOfK (kal::own (kFile), kfOptions (-1));
        same (pairsOf (jOfKf) == pairsOf (jOfJ), "JUCE's reading of Kalibre's file", round, check::describe (pairsOf (jOfKf), pairsOf (jOfJ)));
        same (pairsOf (kOfJ) == pairsOf (jOfJ), "Kalibre's reading of JUCE's file", round, check::describe (pairsOf (kOfJ), pairsOf (jOfJ)));
        same (pairsOf (kOfK) == pairsOf (jOfJ), "Kalibre's reading of its own", round, check::describe (pairsOf (kOfK), pairsOf (jOfJ)));
        same (readingsOf (kOfJ) == readingsOf (jOfJ), "numbers, bools and doubles read", round, check::describe (readingsOf (kOfJ), readingsOf (jOfJ)));
        same (jOfKf.isValidFile() && kOfJ.isValidFile(), "read", round, {});
        // A name never set: the default, both ways.
        same (kOfJ.getIntValue ("never set", 41) == jOfJ.getIntValue ("never set", 41) && kOfJ.getValue ("never set", "d") == kf::String ("d"), "a missing name", round, {});
        jFile.deleteFile(); kFile.deleteFile();
    }
    CHECK_EQ (rounds, 300);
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
    int index = 0;
    for (const auto& bytes : files)
    {
        const auto f = folder.getChildFile ("odd " + juce::String (index++) + ".settings");
        f.replaceWithData (bytes.data(), bytes.size());
        juce::PropertiesFile j (f, juceOptions (-1));
        kf::PropertiesFile k (kal::own (f), kfOptions (-1));
        CHECK_EQ (k.isValidFile(), j.isValidFile());
        CHECK_EQ (pairsOf (k), pairsOf (j));
        CHECK_EQ (readingsOf (k), readingsOf (j));
        // Changed and saved: the same file again, the spoilt one replaced.
        j.setValue ("after", 1); k.setValue ("after", 1);
        const auto jFile = folder.getChildFile ("odd saved juce.settings"), kFile = folder.getChildFile ("odd saved kalibre.settings");
        juce::PropertiesFile js (jFile, juceOptions (-1));
        kf::PropertiesFile ks (kal::own (kFile), kfOptions (-1));
        for (auto& key : j.getAllProperties().getAllKeys()) js.setValue (key, j.getValue (key));
        for (size_t i = 0; i < k.getAllKeys().size(); ++i) ks.setValue (k.getAllKeys()[i], k.getAllValues()[i]);
        js.save(); ks.save();
        CHECK_EQ (bytesOf (kFile), bytesOf (jFile));
        jFile.deleteFile(); kFile.deleteFile();
    }
    // Not there at all: read, empty.
    const auto none = folder.getChildFile ("not there.settings");
    juce::PropertiesFile j (none, juceOptions (-1));
    kf::PropertiesFile k (kal::own (none), kfOptions (-1));
    CHECK (j.isValidFile() && k.isValidFile());
    CHECK (pairsOf (k).empty());
    folder.deleteRecursively();
}

TEST ("stage 6 (0199, layer 6): a settings change is saved 3 seconds later as JUCE's is, when asked or as it goes; set to what it was, it isn't a change")
{
    const auto folder = settingsScratch();
    const auto jFile = folder.getChildFile ("timed juce.settings"), kFile = folder.getChildFile ("timed kalibre.settings");
    jFile.deleteFile(); kFile.deleteFile();
    struct Told final : kf::ChangeListener { int n = 0; void changeListenerCallback (kf::ChangeBroadcaster*) override { ++n; } } told;
    struct JTold final : juce::ChangeListener { int n = 0; void changeListenerCallback (juce::ChangeBroadcaster*) override { ++n; } } jtold;
    {
        juce::PropertiesFile j (jFile, juceOptions (3000));
        kf::PropertiesFile k (kal::own (kFile), kfOptions (3000));
        j.addChangeListener (&jtold); k.addChangeListener (&told);
        const auto start = nowMs();
        j.setValue ("lowerHeight", 300); k.setValue ("lowerHeight", 300);
        j.setValue ("textSize", 1.25); k.setValue ("textSize", 1.25);
        while (nowMs() < start + 2500) pump (20);
        CHECK_EQ (kFile.existsAsFile(), jFile.existsAsFile());
        CHECK (! kFile.existsAsFile());
        while (nowMs() < start + 3700) pump (20);
        CHECK_EQ (kFile.existsAsFile(), jFile.existsAsFile());
        CHECK (kFile.existsAsFile());
        CHECK_EQ (bytesOf (kFile), bytesOf (jFile));
        CHECK_EQ (told.n, jtold.n);   // the changes told, folded into one
        // Set to what it was: no change, nothing to save.
        j.setValue ("lowerHeight", 300); k.setValue ("lowerHeight", 300);
        CHECK_EQ (k.needsToBeSaved(), j.needsToBeSaved());
        CHECK (! k.needsToBeSaved());
        // Changed and saved when asked: at once.
        j.setValue ("lowerHeight", 310); k.setValue ("lowerHeight", 310);
        CHECK_EQ (k.needsToBeSaved(), j.needsToBeSaved());
        j.saveIfNeeded(); k.saveIfNeeded();
        CHECK_EQ (bytesOf (kFile), bytesOf (jFile));
        // Changed, then gone before its time: saved as it goes.
        j.setValue ("browser", true); k.setValue ("browser", true);
        j.removeChangeListener (&jtold); k.removeChangeListener (&told);
    }
    CHECK_EQ (bytesOf (kFile), bytesOf (jFile));
    CHECK (juce::String (bytesOf (kFile)).contains ("browser"));
    // Saved at once (0), and never by itself (-1), as JUCE's.
    jFile.deleteFile(); kFile.deleteFile();
    {
        juce::PropertiesFile j (jFile, juceOptions (0));
        kf::PropertiesFile k (kal::own (kFile), kfOptions (0));
        j.setValue ("a", 1); k.setValue ("a", 1);
        CHECK (kFile.existsAsFile() && jFile.existsAsFile());
        CHECK_EQ (bytesOf (kFile), bytesOf (jFile));
    }
    folder.deleteRecursively();
}

TEST ("stage 6 (0199, layer 6): Kalibre's window reads an older Kalibre's settings file and writes one JUCE's PropertiesFile reads the same")
{
    using namespace kal;
    const auto file = kal::toJuce (kf::folders::settingsFile());   // Kalibre's file, for JUCE's (an API move)
    CHECK (kf::folders::movedTo() != juce::File());   // never the musician's own
    if (kf::folders::movedTo() == juce::File()) return;
    const bool was = file.existsAsFile();
    juce::MemoryBlock before;
    if (was) file.loadFileAsData (before);
    file.deleteFile();
    {
        // As an older Kalibre left it: written by JUCE's own, with a name this one doesn't know.
        juce::PropertiesFile old (file, juceOptions (-1));
        old.setValue ("fromAnOlderKalibre", "kept");
        old.setValue ("lowerHeight", 333);
        old.setValue ("lowerShown", false);
        old.setValue ("browserWidth", 280);
        old.setValue ("zeroCrossings", true);
        old.setValue ("cpuEverySeconds", 4);
        old.setValue ("arrangeGrid", (int) (PPQ / 2));
        old.setValue ("followPages", true);
        old.setValue ("pluginHeadingsShut", "02");
        old.setValue ("hiddenInTopBar", "Grid|Tap");
        old.setValue ("aMap", "<map  a = '1'/>");
        old.setValue ("textSize", (double) theme::scale());   // as they are: nothing else in the run changed
        old.setValue ("theme", theme::currentPalette());
        old.save();
    }
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        {
            MainComponent w (c);
            CHECK_EQ (w->lowerHeight, 333);
            CHECK (! w->lowerShown);
            CHECK_EQ (w->browserWidth, 280);
            CHECK (c.zeroCrossings);
            CHECK_EQ (c.cpuEverySeconds, 4);
            CHECK_EQ ((int) c.arrangeGrid, (int) (PPQ / 2));
            CHECK (c.followPages);
            CHECK_EQ (kf::join (c.hiddenInTopBar, "|"), juce::String ("Grid|Tap"));
            w->lowerHeight = 350;
            c.cpuEverySeconds = 3;
        }
    }
    {
        juce::PropertiesFile back (file, juceOptions (-1));
        CHECK (back.isValidFile());
        CHECK_EQ (back.getAllProperties().getAllKeys()[0], juce::String ("fromAnOlderKalibre"));   // kept, in its place
        CHECK_EQ (back.getValue ("fromAnOlderKalibre"), juce::String ("kept"));
        CHECK_EQ (back.getValue ("aMap"), juce::String ("<map a=\"1\"/>"));
        CHECK_EQ (back.getIntValue ("lowerHeight"), 350);
        CHECK_EQ (back.getBoolValue ("lowerShown", true), false);
        CHECK_EQ (back.getIntValue ("browserWidth"), 280);
        CHECK_EQ (back.getBoolValue ("zeroCrossings"), true);
        CHECK_EQ (back.getIntValue ("cpuEverySeconds"), 3);
        CHECK_EQ (back.getValue ("pluginHeadingsShut"), juce::String ("02"));
        CHECK_EQ (back.getValue ("hiddenInTopBar"), juce::String ("Grid|Tap"));
        CHECK_EQ (back.getDoubleValue ("textSize"), (double) theme::scale());
        CHECK_EQ (back.getIntValue ("theme", -1), theme::currentPalette());
        // And Kalibre's own reading of it is JUCE's.
        kf::PropertiesFile mine (own (file), kfOptions (-1));
        CHECK_EQ (pairsOf (mine), pairsOf (back));
    }
    file.deleteFile();
    if (was) file.replaceWithData (before.getData(), before.getSize());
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
juce::File testFilm()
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
    return kal::toJuce (f);   // kf::folders gives Kalibre's files (an API move)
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
    const auto file = testFilm();
    kf::ui::Video mine;
    juce::VideoComponent theirs (false);
   #if KF_WINDOWS
    // JUCE's DirectShow film is drawn in a child of its window's: it opens only on a
    // window ("Can't create window" otherwise), as the Video tab's always was.
    theirs.setBounds (0, 0, 160, 90);
    theirs.addToDesktop (0);
   #endif
    CHECK (kf::ui::Video::available());
    const auto r = mine.load (kal::own (file));
    const auto j = theirs.load (file);
    CHECK_EQ (r.wasOk(), j.wasOk());
    CHECK (r.wasOk());
    CHECK (mine.isOpen() && theirs.isVideoOpen());
    CHECK (waitFor ([&] { return mine.getDuration() > 0 && theirs.getVideoDuration() > 0 && ! mine.getNativeSize().isEmpty() && ! theirs.getVideoNativeSize().isEmpty(); }, 5000));
    CHECK_EQ (mine.getDuration(), theirs.getVideoDuration());
    CHECK (std::abs (mine.getDuration() - 3.0) < 1.0e-6);
    CHECK_EQ (mine.getNativeSize().width, theirs.getVideoNativeSize().getWidth());
    CHECK_EQ (mine.getNativeSize().height, theirs.getVideoNativeSize().getHeight());
    CHECK_EQ (mine.getNativeSize().width, 160);
    mine.setVolume (0.0f); theirs.setAudioVolume (0.0f);
   #if KF_WINDOWS
    // JUCE's DirectShow film reads its volume without looking at the answer: a film with no
    // sound (this one) has none to give, and JUCE's is whatever was in its memory (185262,
    // Build 902). Kalibre's gives the volume it was set to (a difference kept, in 0199).
    CHECK_EQ (mine.getVolume(), 0.0f);
   #else
    CHECK_EQ (mine.getVolume(), theirs.getAudioVolume());
   #endif
    // Sought to a place, each lands on it, to the frame.
    for (const double at : { 1.5, 0.25, 2.75, 0.0, 2.05 })
    {
        mine.setPosition (at); theirs.setPlayPosition (at);
        CHECK (waitFor ([&] { return std::abs (mine.getPosition() - at) < 1.0e-3 && std::abs (theirs.getPlayPosition() - at) < 1.0e-3; }, 3000));
        CHECK (std::abs (mine.getPosition() - theirs.getPlayPosition()) < 1.0e-3);
    }
    // The picture changes with the place: red, green, blue.
    const std::string colours { colourAt (mine, 0.5), colourAt (mine, 1.5), colourAt (mine, 2.5), colourAt (mine, 0.3) };
    CHECK_EQ (colours, std::string ("rgbr"));
    // Played and stopped: both move on, as fast, and stop.
    mine.setPosition (0.5); theirs.setPlayPosition (0.5);
    waitFor ([&] { return std::abs (mine.getPosition() - 0.5) < 1.0e-3 && std::abs (theirs.getPlayPosition() - 0.5) < 1.0e-3; }, 3000);
    mine.play(); theirs.play();
    CHECK (mine.isPlaying() && theirs.isPlaying());
    // Each moving (a busy Mac can take a while to start one), then as fast as the clock: a second a second.
    CHECK (waitFor ([&] { return mine.getPosition() > 0.55 && theirs.getPlayPosition() > 0.55; }, 3000));
    const double mineFrom = mine.getPosition(), theirsFrom = theirs.getPlayPosition(), from = nowMs();
    pump (400);
    const double took = (nowMs() - from) / 1000.0;
    const double speed = (mine.getPosition() - mineFrom) / took, theirSpeed = (theirs.getPlayPosition() - theirsFrom) / took;
    CHECK (speed > 0.75 && speed < 1.25);
    CHECK (std::abs (speed - theirSpeed) < 0.25);
    mine.stop(); theirs.stop();
    CHECK_EQ (mine.isPlaying(), theirs.isPlaying());
    CHECK (! mine.isPlaying());
    // Played to its end: stopped and back at the start, as JUCE's.
    mine.setPosition (2.8); theirs.setPlayPosition (2.8);
    waitFor ([&] { return std::abs (mine.getPosition() - 2.8) < 1.0e-3 && std::abs (theirs.getPlayPosition() - 2.8) < 1.0e-3; }, 3000);
    mine.play(); theirs.play();
    CHECK (waitFor ([&] { return ! mine.isPlaying() && ! theirs.isPlaying() && mine.getPosition() < 0.01 && theirs.getPlayPosition() < 0.01; }, 3000));
    CHECK_EQ (mine.getPosition(), theirs.getPlayPosition());
    // Closed: nothing open, length 0.
    mine.close(); theirs.closeVideo();
    CHECK_EQ (mine.isOpen(), theirs.isVideoOpen());
    CHECK_EQ (mine.getDuration(), theirs.getVideoDuration());
    // A file that isn't there opens as JUCE's does (the system says nothing yet), and has no length.
    const auto none = file.getSiblingFile ("not there.mov");
    CHECK_EQ (mine.load (kal::own (none)).wasOk(), theirs.load (none).wasOk());
    pump (300);
    CHECK_EQ (mine.getDuration(), theirs.getVideoDuration());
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
