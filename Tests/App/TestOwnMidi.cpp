// Kalibre's own MIDI ports (decision 0193, layer 6 of stage 2), beside JUCE's:
// kf::coremidi on the Mac, kf::alsamidi on Linux (ALSA's sequencer; CI loads
// its kernel module, and without it these say so and stop), kf::winmidi on
// Windows. The Mac and Linux make ports of their own to test with; WinMM
// can't, so on Windows the ports already there are used (CI's has Microsoft's
// GS Wavetable Synth, an output, and no inputs).
// JUCE's own ports are asked beside Kalibre's while JUCE is here; the ports are this
// computer's own, so nothing is kept: without JUCE, Kalibre's are held to the system's
// own and the ports the tests make (0199 layer 7, piece 8, as the disk's roots).
#include "Check.h"
#include "References.h"   // KALIBRE_TESTS_ASK_JUCE
#if KALIBRE_TESTS_ASK_JUCE
 #include "JuceForTests.h"
#endif
#include "Threads.h"
#include "Clock.h"
#include "Messages.h"
#include "MidiBuffer.h"
#include "MidiMessage.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnMidi.h"

#if KF_MAC
 #include "CoreMidi.h"
namespace md = kf::coremidi;
 #define KAL_TEST_MIDI 1
 #define KAL_TEST_VIRTUAL 1
#elif KF_LINUX && KF_HAS_ALSA
 #include "AlsaMidi.h"
namespace md = kf::alsamidi;
 #define KAL_TEST_MIDI 1
 #define KAL_TEST_VIRTUAL 1
#elif KF_WINDOWS
 #include "WinMidi.h"
namespace md = kf::winmidi;
 #define KAL_TEST_MIDI 1
 #define KAL_TEST_VIRTUAL 0
#else
 #define KAL_TEST_MIDI 0
#endif

#if KAL_TEST_MIDI
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>

using namespace kal;

namespace
{
bool ready()
{
   #if KF_LINUX
    if (! md::available()) { std::printf ("  no ALSA sequencer on this machine (/dev/snd/seq)\n"); return false; }
   #endif
    return true;
}
} // namespace

TEST ("MIDI devices (0193, layer 6): Kalibre's own MIDI is on the same clock as JUCE's")
{
    const double mine = md::now() * 1000.0, theirs = kf::time::msCounterHiRes();
    std::printf ("  Kalibre's %.3f ms, JUCE's %.3f ms\n", mine, theirs);
    CHECK (std::abs (mine - theirs) < 1.0);
}

namespace
{
using Bytes = std::vector<std::uint8_t>;

// Everything one side heard, in order, as whole messages.
struct Heard
{
    std::mutex lock;
    std::vector<Bytes> messages;
    void add (const std::uint8_t* b, int n) { std::lock_guard<std::mutex> l (lock); messages.emplace_back (b, b + n); }
    size_t count() { std::lock_guard<std::mutex> l (lock); return messages.size(); }
};

#if KALIBRE_TESTS_ASK_JUCE
struct JuceHeard final : public juce::MidiInputCallback
{
    Heard heard;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override { heard.add (m.getRawData(), m.getRawDataSize()); }
};
#endif

// A song's worth of kinds: notes, controllers, a program change, pitch bend, pressure,
// the clock and song position, and system exclusive short, exactly six, and long.
std::vector<Bytes> testMessages()
{
    std::vector<Bytes> m { { 0x90, 60, 100 }, { 0xB3, 7, 99 }, { 0xC5, 12 }, { 0xE0, 0x00, 0x40 }, { 0xD2, 77 }, { 0xF8 },
                           { 0xF2, 0x10, 0x02 }, { 0x80, 60, 0 }, { 0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7 },
                           { 0xF0, 1, 2, 3, 4, 5, 6, 0xF7 } };
    Bytes longOne { 0xF0 };
    for (int i = 0; i < 300; ++i) longOne.push_back ((std::uint8_t) (i % 128));
    longOne.push_back (0xF7);
    m.push_back (longOne);
    m.push_back ({ 0xA1, 64, 30 });
    return m;
}

std::string show (const Bytes& b)
{
    std::string s;
    char hex[8];
    for (size_t i = 0; i < b.size() && i < 8; ++i) { std::snprintf (hex, sizeof (hex), "%x ", (int) b[i]); s += hex; }
    if (b.size() > 8) s += "… (" + std::to_string (b.size()) + " bytes)";
    while (! s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

using Listed = std::vector<std::pair<std::string, std::string>>;   // name, identifier

#if KALIBRE_TESTS_ASK_JUCE
Listed listedByJuce (bool inputs, bool sortThem = true)
{
    Listed v;
    for (auto& d : inputs ? juce::MidiInput::getAvailableDevices() : juce::MidiOutput::getAvailableDevices())
        v.push_back ({ d.name.toStdString(), d.identifier.toStdString() });
    if (sortThem) std::sort (v.begin(), v.end());
    return v;
}
#endif

Listed sorted (const std::vector<md::Port>& a)
{
    Listed v;
    for (auto& d : a) v.push_back ({ d.name, d.identifier });
    std::sort (v.begin(), v.end());
    return v;
}

bool has (const Listed& l, const std::string& name)
{
    return std::any_of (l.begin(), l.end(), [&] (auto& p) { return p.first == name; });
}
} // namespace

TEST ("MIDI devices (0193, layer 6): Kalibre's own MIDI lists the system's ports with JUCE's names and identifiers (kept in songs)")
{
    if (! ready()) return;
   #if KAL_TEST_VIRTUAL
    md::VirtualSource source ("Kalibre Test Keyboard");
    md::VirtualDestination destination ("Kalibre Test Synth", [] (const std::uint8_t*, int, double) {});
   #endif
    kf::messages::runDispatchLoopUntil (300);
    for (bool inputs : { true, false })
    {
        const auto mine = sorted (inputs ? md::sources() : md::destinations());
        std::printf ("  %s: Kalibre's %d\n", inputs ? "inputs" : "outputs", (int) mine.size());
       #if KAL_TEST_VIRTUAL
        CHECK (has (mine, inputs ? "Kalibre Test Keyboard" : "Kalibre Test Synth"));   // the port made, by its name
       #endif
        for (auto& [n, id] : mine) CHECK (! n.empty() && ! id.empty());
       #if KALIBRE_TESTS_ASK_JUCE
        const auto theirs = listedByJuce (inputs);
        for (auto& [n, id] : mine) std::printf ("    %s  [%s]%s\n", n.c_str(), id.c_str(), std::find (theirs.begin(), theirs.end(), std::make_pair (n, id)) == theirs.end() ? "  NOT JUCE'S" : "");
        for (auto& [n, id] : theirs) if (std::find (mine.begin(), mine.end(), std::make_pair (n, id)) == mine.end()) std::printf ("    JUCE's only: %s [%s]\n", n.c_str(), id.c_str());
        CHECK (theirs == mine);
        #if ! KF_MAC
        // In JUCE's order too (it keeps them by identifier).
        std::vector<std::string> theirOrder, myOrder;
        for (auto& d : listedByJuce (inputs, false)) theirOrder.push_back (d.second);
        for (auto& d : inputs ? md::sources() : md::destinations()) myOrder.push_back (d.identifier);
        CHECK (theirOrder == myOrder);
        #endif
       #endif
    }
}

TEST ("stage 6 (0199, layer 7): the MIDI ports the track menus and the Studio panel offer are Kalibre's own, with JUCE's names and identifiers, in JUCE's order")
{
    if (! ready()) return;
   #if KAL_TEST_VIRTUAL
    md::VirtualSource source ("Kalibre Test Keyboard");
    md::VirtualDestination destination ("Kalibre Test Synth", [] (const std::uint8_t*, int, double) {});
   #endif
    kf::messages::runDispatchLoopUntil (300);
    for (bool inputs : { true, false })
    {
        std::vector<std::string> theirs, mine;
        for (auto& d : inputs ? ownmidi::inputPorts() : ownmidi::outputPorts())
            mine.push_back (d.name + " [" + d.identifier + "]");
       #if KALIBRE_TESTS_ASK_JUCE
        for (auto& d : listedByJuce (inputs, false)) theirs.push_back (d.first + " [" + d.second + "]");
        {
            // What stands in for JUCE's once it's gone, the system's own order, is JUCE's.
            std::vector<std::string> systems;
            for (auto& d : inputs ? md::sources() : md::destinations()) systems.push_back (d.name + " [" + d.identifier + "]");
            CHECK (systems == theirs);
        }
       #else
        // The system's own, in its order (the menus' is JUCE's, which was the system's).
        for (auto& d : inputs ? md::sources() : md::destinations()) theirs.push_back (d.name + " [" + d.identifier + "]");
       #endif
        std::printf ("  %s: JUCE's %d, Kalibre's %d\n", inputs ? "keyboards in" : "ports out", (int) theirs.size(), (int) mine.size());
        for (size_t i = 0; i < std::max (theirs.size(), mine.size()); ++i)
        {
            const auto a = i < theirs.size() ? theirs[i] : std::string ("-"), b = i < mine.size() ? mine[i] : std::string ("-");
            std::printf ("    %s%s\n", a.c_str(), a == b ? "" : ("   | Kalibre's: " + b).c_str());
        }
        CHECK (theirs == mine);
    }
}

#if KAL_TEST_VIRTUAL
TEST ("MIDI devices (0193, layer 6): Kalibre's own MIDI hears a source's every message whole, long system exclusive too, as JUCE's input does")
{
    if (! ready()) return;
    md::VirtualSource source ("Kalibre Test Keyboard");
    auto listed = [&]
    {
       #if KALIBRE_TESTS_ASK_JUCE
        for (auto& d : listedByJuce (true, false)) if (d.second == source.identifier()) return true;
       #else
        for (auto& d : md::sources()) if (d.identifier == source.identifier()) return true;
       #endif
        return false;
    };
    for (int t = 0; t < 3000 && ! listed(); t += 10) kf::messages::runDispatchLoopUntil (10);
    Heard mine;
    md::Input in;
    const auto error = in.open (source.identifier(), [&] (const std::uint8_t* b, int n, double) { mine.add (b, n); });
    CHECK (error.empty());
   #if KALIBRE_TESTS_ASK_JUCE
    JuceHeard theirs;
    auto juceIn = juce::MidiInput::openDevice (juce::String (source.identifier().c_str()), &theirs);
    CHECK (juceIn != nullptr);
    if (juceIn) juceIn->start();
    auto theirCount = [&] { return theirs.heard.count(); };
   #else
    auto theirCount = [] { return (size_t) -1; };   // none to wait for
   #endif
    const auto sent = testMessages();
    for (auto& m : sent) { source.send (m.data(), (int) m.size()); kf::Thread::sleep (2); }
    for (int t = 0; t < 2000 && (mine.count() < sent.size() || theirCount() < sent.size()); t += 10)
        kf::messages::runDispatchLoopUntil (10);
    std::printf ("  sent %d, Kalibre's heard %d\n", (int) sent.size(), (int) mine.count());
    CHECK_EQ (mine.count(), sent.size());
    for (size_t k = 0; k < std::min (mine.count(), sent.size()); ++k)
        if (mine.messages[k] != sent[k]) { std::printf ("    %d: sent %s, heard %s\n", (int) k, show (sent[k]).c_str(), show (mine.messages[k]).c_str()); CHECK (false); }
   #if KALIBRE_TESTS_ASK_JUCE
    std::printf ("  JUCE's heard %d\n", (int) theirs.heard.count());
    if (juceIn) { juceIn->stop(); CHECK (mine.messages == theirs.heard.messages); }
   #endif
    in.close();
}

TEST ("MIDI devices (0193, layer 6): Kalibre's own MIDI sends whole messages to a destination, now or held until a time")
{
    if (! ready()) return;
    Heard heard;
    std::atomic<double> lastAt { 0 };
    md::VirtualDestination destination ("Kalibre Test Synth", [&] (const std::uint8_t* b, int n, double) { heard.add (b, n); lastAt = md::now(); });
    kf::messages::runDispatchLoopUntil (200);
    md::Output out;
    CHECK (out.open (destination.identifier()).empty());
    const auto sent = testMessages();
    Bytes all;
    for (auto& m : sent) all.insert (all.end(), m.begin(), m.end());
    out.send (all.data(), (int) all.size());   // all of them in one call
    for (int t = 0; t < 2000 && heard.count() < sent.size(); t += 10) kf::messages::runDispatchLoopUntil (10);
    CHECK_EQ (heard.count(), sent.size());
    for (size_t k = 0; k < std::min (heard.count(), sent.size()); ++k)
        if (heard.messages[k] != sent[k]) { std::printf ("    %d: sent %s, arrived %s\n", (int) k, show (sent[k]).c_str(), show (heard.messages[k]).c_str()); CHECK (false); }
    // Held until its time (MIDI clock sent ahead, 0033).
    const double when = md::now() + 0.1;
    const std::uint8_t clock[] { 0xF8 };
    out.send (clock, 1, when);
    for (int t = 0; t < 2000 && heard.count() < sent.size() + 1; t += 5) kf::messages::runDispatchLoopUntil (5);
    std::printf ("  %d arrived whole; the held clock arrived %.1f ms after its time\n", (int) heard.count() - 1, (lastAt.load() - when) * 1000.0);
    CHECK_EQ (heard.count(), sent.size() + 1);
    CHECK (lastAt.load() > when - 0.002);
    out.close();
}

TEST ("MIDI devices (0193, layer 6): Kalibre's own MIDI is told when a port comes or goes")
{
    if (! ready()) return;
    std::atomic<int> told { 0 };
    auto watch = md::watchPorts ([&] { told.fetch_add (1); });
    {
        md::VirtualSource source ("Kalibre Test Keyboard 2");
        for (int t = 0; t < 2000 && told.load() == 0; t += 10) kf::messages::runDispatchLoopUntil (10);
        CHECK (told.load() > 0);
    }
    const int before = told.load();
    for (int t = 0; t < 2000 && told.load() == before; t += 10) kf::messages::runDispatchLoopUntil (10);
    std::printf ("  told %d times as a port came and went\n", told.load());
    CHECK (told.load() > before);
}
TEST ("MIDI devices (0193, layer 6): with Kalibre's own, every input is listened to, a keyboard plugged in later too, each message with its port's identifier")
{
    if (! ready()) return;
    std::mutex lock;
    std::vector<std::pair<kf::String, kf::midi::Message>> heard;
    ownmidi::Inputs inputs ([&] (const kf::String& id, const kf::midi::Message& m) { std::lock_guard<std::mutex> l (lock); heard.push_back ({ id, m }); });
    const int before = inputs.count();
    md::VirtualSource keyboard ("Kalibre Test Keyboard 3");   // plugged in now
    for (int t = 0; t < 3000 && inputs.count() == before; t += 10) kf::messages::runDispatchLoopUntil (10);
    CHECK_EQ (inputs.count(), before + 1);
    const std::uint8_t note[] { 0x91, 64, 90 };
    keyboard.send (note, 3);
    for (int t = 0; t < 2000; t += 10)
    {
        { std::lock_guard<std::mutex> l (lock); if (! heard.empty()) break; }
        kf::messages::runDispatchLoopUntil (10);
    }
    std::lock_guard<std::mutex> l (lock);
    std::printf ("  listening to %d, then %d; heard %d\n", before, inputs.count(), (int) heard.size());
    CHECK_EQ ((int) heard.size(), 1);
    if (! heard.empty())
    {
        CHECK_EQ (heard[0].first, kf::String (keyboard.identifier().c_str()));
        CHECK (heard[0].second.isNoteOn() && heard[0].second.getNoteNumber() == 64 && heard[0].second.getChannel() == 2);
        // Timed by JUCE's clock: within a moment of now.
        CHECK (std::abs (heard[0].second.getTimeStamp() - kf::time::msCounterHiRes() * 0.001) < 1.0);
    }
}

TEST ("MIDI devices (0193, layer 6): Kalibre's own output sends a block of MIDI clock each at its own time (sync, 0033), on the same clock as JUCE's")
{
    if (! ready()) return;
    std::mutex lock;
    std::vector<double> arrived;
    md::VirtualDestination gear ("Kalibre Test Drum Machine", [&] (const std::uint8_t* b, int n, double)
    {
        // The time it was meant for is passed too: when it really came is what's checked.
        if (n == 1 && b[0] == 0xF8) { std::lock_guard<std::mutex> l (lock); arrived.push_back (md::now()); }
    });
    kf::messages::runDispatchLoopUntil (200);
    // Kalibre's own, and beside it what shows how busy the machine is: JUCE's output (its
    // background thread) while JUCE is here, else a plain thread woken at each time. The
    // same block each, timed the same way: on a busy machine (CI's) both are late, so
    // Kalibre's is held to the other.
    double worst[2] { 0, 0 };
    for (bool own : { true, false })
    {
        { std::lock_guard<std::mutex> l (lock); arrived.clear(); }
        const double startMs = kf::time::msCounterHiRes() + 50.0;
        std::unique_ptr<ownmidi::Output> out;
       #if KALIBRE_TESTS_ASK_JUCE
        // JUCE's own output with its background thread (openOutput's way back to it is gone,
        // 0199 layer 7, piece 5b).
        std::unique_ptr<juce::MidiOutput> theirs;
       #endif
        std::thread plain;
        if (own)
        {
            out = ownmidi::openOutput (kf::String (gear.identifier().c_str()));
            CHECK (out != nullptr);
            if (out == nullptr) return;
            kf::midi::Buffer block;
            for (int k = 0; k < 6; ++k) block.addEvent (kf::midi::Message::midiClock(), k * 960);   // every 20 ms at 48 kHz
            out->sendBlockOfMessages (block, startMs, 48000.0);
        }
        else
        {
           #if KALIBRE_TESTS_ASK_JUCE
            if ((theirs = juce::MidiOutput::openDevice (juce::String (gear.identifier().c_str()))) != nullptr) theirs->startBackgroundThread();
            CHECK (theirs != nullptr);
            if (theirs == nullptr) return;
            juce::MidiBuffer block;
            for (int k = 0; k < 6; ++k) block.addEvent (juce::MidiMessage::midiClock(), k * 960);
            theirs->sendBlockOfMessages (block, startMs, 48000.0);
           #else
            plain = std::thread ([&]
            {
                for (int k = 0; k < 6; ++k)
                {
                    const double at = startMs + 20.0 * (double) k;
                    while (kf::time::msCounterHiRes() < at - 1.0) kf::Thread::sleep (1);
                    while (kf::time::msCounterHiRes() < at) {}
                    std::lock_guard<std::mutex> l (lock);
                    arrived.push_back (md::now());
                }
            });
           #endif
        }
        for (int t = 0; t < 2000; t += 5)
        {
            { std::lock_guard<std::mutex> l (lock); if (arrived.size() == 6) break; }
            kf::messages::runDispatchLoopUntil (5);
        }
        if (plain.joinable()) plain.join();
        std::lock_guard<std::mutex> l (lock);
        CHECK_EQ ((int) arrived.size(), 6);
        for (size_t k = 0; k < arrived.size(); ++k) worst[own ? 0 : 1] = std::max (worst[own ? 0 : 1], std::abs (arrived[k] * 1000.0 - (startMs + 20.0 * (double) k)));
    }
   #if KALIBRE_TESTS_ASK_JUCE
    std::printf ("  6 clocks, each within %.2f ms of its time (JUCE's: %.2f ms)\n", worst[0], worst[1]);
   #else
    std::printf ("  6 clocks, each within %.2f ms of its time (a plain thread's: %.2f ms)\n", worst[0], worst[1]);
   #endif
    CHECK (worst[0] < std::max (2.0, worst[1] + 1.0));
}
#endif

#if ! KAL_TEST_VIRTUAL
TEST ("MIDI devices (0193, layer 6): Kalibre's own MIDI opens every output JUCE's does and sends to it, now and at a time")
{
    // Without JUCE, every one the system lists (as JUCE's opened each on CI's PC).
    for (auto& d : md::destinations())
    {
        bool theyOpened = true;
       #if KALIBRE_TESTS_ASK_JUCE
        {
            auto theirs = juce::MidiOutput::openDevice (juce::String (d.identifier.c_str()));
            theyOpened = theirs != nullptr;
        }   // WinMM's ports take one user at a time
       #endif
        auto mine = ownmidi::openOutput (kf::String (d.identifier.c_str()));
        std::printf ("  %s [%s]: JUCE's %s, Kalibre's %s\n", d.name.c_str(), d.identifier.c_str(),
                     theyOpened ? "opened" : "didn't open", mine != nullptr ? "opened" : "didn't open");
        CHECK_EQ (mine != nullptr, theyOpened);
        if (mine == nullptr) continue;
        mine->sendMessageNow (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 1));   // Kalibre's own (an API move, piece 5a)
        kf::midi::Buffer block;   // Kalibre's own (an API move, 0199 layer 7, piece 5a)
        block.addEvent (kf::midi::Message::noteOff (1, 60), 480);
        block.addEvent (kf::midi::Message::allNotesOff (1), 960);
        mine->sendBlockOfMessages (block, kf::time::msCounterHiRes() + 20.0, 48000.0);
        kf::Thread::sleep (100);
    }
}

TEST ("MIDI devices (0193, layer 6): with Kalibre's own, every MIDI input there is listened to")
{
    ownmidi::Inputs inputs ([] (const kf::String&, const kf::midi::Message&) {});   // an API move (piece 5a)
    std::printf ("  %d inputs, %d listened to\n", (int) md::sources().size(), inputs.count());
    CHECK_EQ (inputs.count(), (int) md::sources().size());
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK_EQ (inputs.count(), juce::MidiInput::getAvailableDevices().size());
   #endif
}
#endif

#endif
