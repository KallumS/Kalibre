// Kalibre's own audio devices on Windows (decision 0193, layer 6 of stage 2):
// WASAPI through kf::wasapi, its three ways (shared, exclusive, low latency),
// beside JUCE's. CI's Windows machine has VB-CABLE installed for them (a
// virtual cable: what's played into "CABLE Input" comes back on "CABLE
// Output"); on a machine with no sound device they say so and stop.
// What JUCE said of VB-CABLE, each way, is kept for Windows (0199 layer 7, piece 8,
// step d: "devices/…-windows.txt", recorded by CI's recording run, where the cable is);
// the rest of the computer's list is its own, held to JUCE's live while JUCE is here.
// Kalibre's own are driven as themselves, and the device manager is Kalibre's own
// (JUCE's ported: an API move).
#include "References.h"   // KALIBRE_TESTS_ASK_JUCE
#include "Check.h"
#include "Threads.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "AudioDevice.h"
#include "DeviceManager.h"
#include "DeviceLines.h"
#include "Maths.h"
#include "OwnAudioDevice.h"

#if KF_WINDOWS
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

using namespace kal;
using namespace kal::testing::deviceLines;
using kf::String;
namespace refs = kal::testing::references;

namespace
{
struct Kind
{
    const char* own;
    const char* keptAs;   // its kept answers' name
   #if KALIBRE_TESTS_ASK_JUCE
    juce::WASAPIDeviceMode juce;
   #endif
};
#if KALIBRE_TESTS_ASK_JUCE
const Kind kinds[] { { owndevices::wasapiTypeName, "shared", juce::WASAPIDeviceMode::shared },
                     { owndevices::wasapiExclusiveTypeName, "exclusive", juce::WASAPIDeviceMode::exclusive },
                     { owndevices::wasapiLowLatencyTypeName, "low-latency", juce::WASAPIDeviceMode::sharedLowLatency } };
#else
const Kind kinds[] { { owndevices::wasapiTypeName, "shared" },
                     { owndevices::wasapiExclusiveTypeName, "exclusive" },
                     { owndevices::wasapiLowLatencyTypeName, "low-latency" } };
#endif

std::unique_ptr<kf::audio::DeviceType> ownKind (const char* name)
{
    for (auto& t : owndevices::makeTypes())
        if (t->getTypeName() == name) return std::move (t);
    return nullptr;
}

// A block's count, size and channels, and what the inputs heard, for either side's callback.
struct Counts
{
    std::atomic<int> blocks { 0 }, wrongSize { 0 }, starts { 0 }, stops { 0 }, ins { -1 }, outs { -1 };
    std::atomic<bool> tone { false };
    std::atomic<float> loudestIn { 0 };
    double phase = 0, rate = 48000;
    int size = 0;
    void block (const float* const* in, int numIns, float* const* o, int numOuts, int n)
    {
        // A 440 Hz tone at half level, if asked; the loudest the inputs heard.
        for (int k = 0; k < n; ++k)
        {
            const float v = tone.load() ? 0.5f * (float) std::sin (phase) : 0.0f;
            phase += 2.0 * kf::pi<double> * 440.0 / rate;
            for (int c = 0; c < numOuts; ++c) o[c][k] = v;
        }
        float most = loudestIn.load();
        for (int c = 0; c < numIns; ++c)
            for (int k = 0; k < n; ++k) most = std::max (most, std::abs (in[c][k]));
        loudestIn = most;
        if (size > 0 && n != size) wrongSize.fetch_add (1);
        ins = numIns;
        outs = numOuts;
        blocks.fetch_add (1);
    }
};

struct Counter final : public kf::audio::DeviceCallback, Counts
{
    void audioDeviceIOCallback (const float* const* in, int numIns, float* const* o, int numOuts, int n) override { block (in, numIns, o, numOuts, n); }
    void audioDeviceAboutToStart (kf::audio::Device* d) override { size = d->getCurrentBufferSizeSamples(); rate = d->getCurrentSampleRate(); starts.fetch_add (1); }
    void audioDeviceStopped() override { stops.fetch_add (1); }
};

#if KALIBRE_TESTS_ASK_JUCE
struct JuceCounter final : public juce::AudioIODeviceCallback, Counts
{
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIns, float* const* o, int numOuts, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        block (in, numIns, o, numOuts, n);
    }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { size = d->getCurrentBufferSizeSamples(); rate = d->getCurrentSampleRate(); starts.fetch_add (1); }
    void audioDeviceStopped() override { stops.fetch_add (1); }
};
juce::BigInteger juceTwo()
{
    juce::BigInteger two;
    two.setRange (0, 2, true);
    return two;
}
#endif

bool anyDevice()
{
    auto t = ownKind (owndevices::wasapiTypeName);
    if (t == nullptr) return false;
    t->scanForDevices();
    if (t->getDeviceNames (false).empty()) { std::printf ("  no sound device on this machine (CI installs VB-CABLE)\n"); return false; }
    return true;
}

// VB-CABLE's two ends, as its driver names them: what's played into its output
// ("Speakers (VB-Audio Virtual Cable)", or "CABLE Input …" in other versions) comes
// back on its input ("CABLE Output (VB-Audio Virtual Cable)").
bool isCableOut (const String& n) { return n.contains ("VB-Audio Virtual Cable") && ! n.contains ("16 Ch") && (n.startsWith ("Speakers") || n.startsWith ("CABLE Input")); }
bool isCableIn (const String& n) { return n.startsWith ("CABLE Output"); }
bool isCable (const std::string& line)
{
    // A listing's line: "  <name>: …".
    const auto name = String (line.substr (2, line.find (": ") == std::string::npos ? std::string::npos : line.find (": ") - 2));
    return isCableOut (name) || isCableIn (name);
}

// The pair the tests play: VB-CABLE's two ends if they're there, else the defaults.
std::pair<String, String> pairOf (kf::audio::DeviceType& t)
{
    const auto outs = t.getDeviceNames (false), ins = t.getDeviceNames (true);
    String out = outs.empty() ? String() : outs[0], in = ins.empty() ? String() : ins[0];
    for (auto& n : outs) if (isCableOut (n)) out = n;
    for (auto& n : ins) if (isCableIn (n)) in = n;
    return { out, in };
}

// One side's pair opened on two channels each way, at the device's own rate and size, and
// played for a second: what it said, as a line (or that it couldn't open this way).
template <typename Played, typename Type, typename Names, typename Bits>
std::string played (Type& type, const Names& out, const Names& in, const Bits& twoChannels)
{
    auto d = owned (type.createDevice (out, in));
    if (d == nullptr) return "not made";
    const auto error = d->open (twoChannels, twoChannels, 0, 0);
    std::printf ("    %s: %s\n", text (type.getTypeName()).c_str(), error.isEmpty() ? "open" : text (error).c_str());
    if (! error.isEmpty()) return "not opened";
    Played counter;
    d->start (&counter);
    kf::Thread::sleep (1000);
    d->stop();
    const double rate = d->getCurrentSampleRate();
    const int size = d->getCurrentBufferSizeSamples();
    const double expected = rate / std::max (1, size);
    std::printf ("      %.0f Hz, %d samples: %d blocks in a second (about %.0f), %d of another size, %d in and %d out given, latency %d in, %d out\n",
                 rate, size, counter.blocks.load(), expected, counter.wrongSize.load(), counter.ins.load(), counter.outs.load(),
                 d->getInputLatencyInSamples(), d->getOutputLatencyInSamples());
    CHECK (counter.blocks.load() > expected * 0.6 && counter.blocks.load() < expected * 1.4);
    CHECK_EQ (counter.wrongSize.load(), 0);
    CHECK_EQ (counter.starts.load(), 1);
    CHECK_EQ (counter.stops.load(), 1);
    CHECK_EQ (counter.outs.load(), std::min (2, (int) d->getOutputChannelNames().size()));
    CHECK_EQ (counter.ins.load(), std::min (2, (int) d->getInputChannelNames().size()));
    const auto line = std::to_string ((int) rate) + " Hz, " + std::to_string (size) + " samples; latency " + std::to_string (d->getInputLatencyInSamples())
                      + " in, " + std::to_string (d->getOutputLatencyInSamples()) + " out; on " + text (d->getActiveInputChannels()) + " in, "
                      + text (d->getActiveOutputChannels()) + " out";
    d->close();
    return line;
}

// Kalibre's lines held to JUCE's: kept for this system, JUCE's own while it's here.
void sameAsJuce (const kf::String& keptName, const std::vector<std::string>& ours, const std::vector<std::string>& juceLive)
{
    const auto kept = refs::juceWordsOnThisSystem (keptName, juceLive);
    for (size_t k = 0; k < std::max (kept.size(), ours.size()); ++k)
    {
        const auto a = k < kept.size() ? kept[k] : std::string ("(none)"), b = k < ours.size() ? ours[k] : std::string ("(none)");
        std::printf ("    Kalibre's: %s%s\n", b.c_str(), a == b ? "" : ("\n    JUCE's:    " + a).c_str());
        CHECK_EQ (a, b);
    }
}
} // namespace

TEST ("devices (0193, layer 6): Kalibre's own WASAPI lists Windows' devices as JUCE's does, all three ways: names, channels, rates, buffer sizes")
{
    if (! anyDevice()) return;
    for (auto& k : kinds)
    {
        auto mine = ownKind (k.own);
        CHECK (mine != nullptr);
        if (mine == nullptr) continue;
        mine->scanForDevices();
        std::printf ("  %s\n", k.own);
       #if KALIBRE_TESTS_ASK_JUCE
        std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (k.juce));
        CHECK (theirs != nullptr);
        if (theirs != nullptr) theirs->scanForDevices();
       #endif
        std::vector<std::string> ours, juces;
        for (bool inputs : { false, true })
        {
            const auto m = listed (*mine, inputs);
            for (auto& l : m) std::printf ("    %s\n", l.c_str());
            for (auto& l : m) if (l.rfind ("  ", 0) == 0 && isCable (l)) ours.push_back (l);
           #if KALIBRE_TESTS_ASK_JUCE
            if (theirs == nullptr) continue;
            const auto t = listed (*theirs, inputs);
            CHECK_EQ (t.size(), m.size());
            for (size_t i = 0; i < std::min (t.size(), m.size()); ++i)
                if (t[i] != m[i]) { std::printf ("    DIFFERENT: JUCE's %s\n", t[i].c_str()); CHECK (false); }
            for (auto& l : t) if (l.rfind ("  ", 0) == 0 && isCable (l)) juces.push_back (l);
            CHECK_EQ (owndevices::ownTypeFor (String (theirs->getTypeName().toRawUTF8())), String (k.own));
           #endif
        }
        // VB-CABLE's ends (CI's), kept as JUCE listed them.
        if (! ours.empty() || refs::file (refs::perSystem (kf::String ("devices/wasapi-listed-") + k.keptAs)).existsAsFile())
            sameAsJuce (kf::String ("devices/wasapi-listed-") + k.keptAs, ours, juces);
    }
    // JUCE's three kinds' names (in an Audio.xml JUCE's wrote) become Kalibre's own.
    CHECK_EQ (owndevices::ownTypeFor ("Windows Audio"), String (owndevices::wasapiTypeName));
    CHECK_EQ (owndevices::ownTypeFor ("Windows Audio (Exclusive Mode)"), String (owndevices::wasapiExclusiveTypeName));
    CHECK_EQ (owndevices::ownTypeFor ("Windows Audio (Low Latency Mode)"), String (owndevices::wasapiLowLatencyTypeName));
}

TEST ("devices (0193, layer 6): Kalibre's own WASAPI plays an output and an input together, all three ways: on time, the same latency and channels as JUCE's")
{
    if (! anyDevice()) return;
    for (auto& k : kinds)
    {
        auto mine = ownKind (k.own);
        if (mine == nullptr) { CHECK (false); continue; }
        mine->scanForDevices();
        const auto [out, in] = pairOf (*mine);
        std::printf ("  %s: %s with %s\n", k.own, out.toRawUTF8(), in.toRawUTF8());
        const std::vector<std::string> ours { played<Counter> (*mine, out, in, channels (3)) };
        std::vector<std::string> juces;
       #if KALIBRE_TESTS_ASK_JUCE
        std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (k.juce));
        if (theirs == nullptr) { CHECK (false); continue; }
        theirs->scanForDevices();
        juces.push_back (played<JuceCounter> (*theirs, toJ (out), toJ (in), juceTwo()));
       #endif
        // Where JUCE's can't open this way (exclusive or low latency may not be offered), neither
        // does Kalibre's. Kept only for VB-CABLE (CI's); elsewhere JUCE's own while it's here.
        if (isCableOut (out) && isCableIn (in)) sameAsJuce (kf::String ("devices/wasapi-played-") + k.keptAs, ours, juces);
        else if (! juces.empty()) CHECK_EQ (juces[0], ours[0]);
    }
}

TEST ("devices (0193, layer 6): what Kalibre's own WASAPI plays into VB-CABLE comes back on its other end, heard")
{
    if (! anyDevice()) return;
    auto mine = ownKind (owndevices::wasapiTypeName);
    mine->scanForDevices();
    const auto [out, in] = pairOf (*mine);
    if (! isCableOut (out) || ! isCableIn (in)) { std::printf ("  VB-CABLE isn't here\n"); return; }
    auto d = mine->createDevice (out, in);
    CHECK (d != nullptr);
    if (d == nullptr) return;
    CHECK (d->open (channels (3), channels (3), 0, 0).isEmpty());
    Counter counter;
    d->start (&counter);
    kf::Thread::sleep (500);
    const float quiet = counter.loudestIn.load();
    counter.tone = true;
    kf::Thread::sleep (1000);
    const float heard = counter.loudestIn.load();
    d->close();
    std::printf ("  before the tone the input's loudest was %.3f; with it, %.3f (played at 0.5)\n", quiet, heard);
    CHECK (quiet < 0.01f);
    CHECK (heard > 0.25f);
}

TEST ("devices (0193, layer 6): with KALIBRE_OWN_DEVICES on Windows, the device manager plays through Kalibre's own WASAPI in place of JUCE's")
{
    if (! anyDevice()) return;
    kf::audio::DeviceManager dm;   // Kalibre's own (JUCE's ported: an API move)
    for (auto& t : owndevices::makeTypes()) dm.addAudioDeviceType (std::move (t));
    dm.initialise (0, 2, nullptr, true);
    dm.setCurrentAudioDeviceType (owndevices::ownTypeFor ("Windows Audio"), true);
    CHECK (dm.getCurrentAudioDevice() != nullptr);
    if (dm.getCurrentAudioDevice() == nullptr) return;
    CHECK_EQ (dm.getCurrentAudioDevice()->getTypeName(), String (owndevices::wasapiTypeName));
    Counter counter;
    dm.addAudioCallback (&counter);
    kf::Thread::sleep (500);
    dm.removeAudioCallback (&counter);
    std::printf ("  %s: %d blocks in half a second\n", dm.getCurrentAudioDevice()->getName().toRawUTF8(), counter.blocks.load());
    CHECK (counter.blocks.load() > 5);
    dm.closeAudioDevice();
}
#endif
