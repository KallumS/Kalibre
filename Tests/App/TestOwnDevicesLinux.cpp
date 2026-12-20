// Kalibre's own audio devices on Linux (decision 0193, layer 6 of stage 2):
// ALSA through kf::alsa and JACK through kf::jack, beside JUCE's. Each test
// makes its own device, so they run on CI with no sound card: ALSA a "null"
// device of its own (ALSA_CONFIG_PATH, its configuration and one more file),
// JACK a server of its own with the dummy driver (jackd, from the jackd2
// package; without it the JACK tests say so and stop). Nothing is heard.
// What JUCE said of the test's own devices is kept for Linux (0199 layer 7, piece 8,
// step d: "devices/…-linux.txt", recorded by CI's recording run); the rest of the
// computer's list is its own, held to JUCE's live while JUCE is here. Kalibre's own are
// driven as themselves, and the device manager is Kalibre's own (JUCE's ported: an API move).
#include "References.h"   // KALIBRE_TESTS_ASK_JUCE
#include "Check.h"
#include "Threads.h"
#include "Messages.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "AudioDevice.h"
#include "DeviceManager.h"
#include "DeviceLines.h"
#include "OwnAudioDevice.h"
#include "Folders.h"
#include "Programs.h"

#if KF_LINUX
#include "Jack.h"
#if KF_HAS_ALSA
#include "Alsa.h"
#include <alsa/asoundlib.h>
#endif

#include <atomic>
#include <cstdlib>
#include <functional>
#include <unistd.h>

using namespace kal;
using namespace kal::testing::deviceLines;
using kf::String;
namespace refs = kal::testing::references;

namespace
{
// What a block's count, size, channels and calls were, for either side's callback.
struct Counts
{
    std::atomic<int> blocks { 0 }, wrongSize { 0 }, starts { 0 }, stops { 0 }, errors { 0 }, ins { -1 }, outs { -1 };
    int size = 0;
    void block (int numIns, float* const* o, int numOuts, int n)
    {
        for (int c = 0; c < numOuts; ++c) std::fill_n (o[c], n, 0.0f);
        if (size > 0 && n != size) wrongSize.fetch_add (1);
        ins = numIns;
        outs = numOuts;
        blocks.fetch_add (1);
    }
};

struct Counter final : public kf::audio::DeviceCallback, Counts
{
    void audioDeviceIOCallback (const float* const*, int numIns, float* const* o, int numOuts, int n) override { block (numIns, o, numOuts, n); }
    void audioDeviceAboutToStart (kf::audio::Device* d) override { size = d->getCurrentBufferSizeSamples(); starts.fetch_add (1); }
    void audioDeviceStopped() override { stops.fetch_add (1); }
    void audioDeviceError (const String& e) override { std::printf ("    told: %s\n", e.toRawUTF8()); errors.fetch_add (1); }
};

#if KALIBRE_TESTS_ASK_JUCE
struct JuceCounter final : public juce::AudioIODeviceCallback, Counts
{
    void audioDeviceIOCallbackWithContext (const float* const*, int numIns, float* const* o, int numOuts, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        block (numIns, o, numOuts, n);
    }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { size = d->getCurrentBufferSizeSamples(); starts.fetch_add (1); }
    void audioDeviceStopped() override { stops.fetch_add (1); }
    void audioDeviceError (const juce::String& e) override { std::printf ("    told: %s\n", e.toRawUTF8()); errors.fetch_add (1); }
};
juce::BigInteger juceTwo()
{
    juce::BigInteger two;
    two.setRange (0, 2, true);
    return two;
}
#endif
kf::audio::Channels two() { return channels (3); }

bool turnUntil (std::function<bool()> done, int ms = 5000)
{
    for (int t = 0; t < ms && ! done(); t += 10) kf::messages::runDispatchLoopUntil (10);
    return done();
}

// The lines of the test's own device (its name at their start) out of a listing.
std::vector<std::string> linesOf (const std::vector<std::string>& listing, const std::string& device)
{
    std::vector<std::string> out;
    for (auto& l : listing) if (l.rfind ("  " + device + ":", 0) == 0) out.push_back (l);
    return out;
}

// Kalibre's listing: the whole of it against JUCE's while JUCE is here; the test's own
// device's lines against JUCE's kept for this system.
void compareListings (kf::audio::DeviceType& mine, [[maybe_unused]] void* theirsOrNull, const char* device, const kf::String& keptName)
{
    mine.scanForDevices();
    std::vector<std::string> ours, juces;
   #if KALIBRE_TESTS_ASK_JUCE
    auto* theirs = static_cast<juce::AudioIODeviceType*> (theirsOrNull);
    if (theirs != nullptr) theirs->scanForDevices();
   #endif
    for (bool inputs : { false, true })
    {
        const auto m = listed (mine, inputs);
        for (auto& l : m) std::printf ("    %s\n", l.c_str());
        for (auto& l : linesOf (m, device)) ours.push_back (l);
        // What's knowable without JUCE: every device listed is made, with channels and rates.
        for (const auto& name : mine.getDeviceNames (inputs))
        {
            auto d = inputs ? mine.createDevice ({}, name) : mine.createDevice (name, {});
            CHECK (d != nullptr);
            if (d != nullptr) CHECK (! d->getAvailableSampleRates().empty());
        }
       #if KALIBRE_TESTS_ASK_JUCE
        if (theirs == nullptr) continue;
        const auto t = listed (*theirs, inputs);
        CHECK_EQ (t.size(), m.size());
        for (size_t k = 0; k < std::min (t.size(), m.size()); ++k)
            if (t[k] != m[k]) { std::printf ("    DIFFERENT: JUCE's %s\n", t[k].c_str()); CHECK (false); }
        for (auto& l : linesOf (t, device)) juces.push_back (l);
       #endif
    }
    const auto kept = refs::juceWordsOnThisSystem (keptName, juces);
    CHECK (! ours.empty());
    CHECK (kept == ours);
    if (kept != ours) for (auto& l : kept) std::printf ("    JUCE's kept: %s\n", l.c_str());
}

// One side's device opened on two channels each way and played: what it said, as a line.
template <typename Played, typename Type, typename Bits>
std::string played (Type& type, const char* out, const char* in, const Bits& twoChannels, int ms, int least, int most)
{
    auto d = owned (type.createDevice (out, in));
    CHECK (d != nullptr);
    if (d == nullptr) return "not made";
    const auto error = d->open (in != nullptr && *in != 0 ? twoChannels : Bits(), twoChannels, 48000, 256);
    std::printf ("  %s: %s\n", text (type.getTypeName()).c_str(), error.isEmpty() ? "open" : text (error).c_str());
    CHECK (error.isEmpty());
    if (! error.isEmpty()) return "not opened: " + text (error);
    Played counter;
    d->start (&counter);
    kf::Thread::sleep (ms);
    d->stop();
    std::printf ("    %.0f Hz, %d samples, %d bits: %d blocks (%d of another size), %d in and %d out given, latency %d in, %d out\n",
                 d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples(), d->getCurrentBitDepth(), counter.blocks.load(), counter.wrongSize.load(),
                 counter.ins.load(), counter.outs.load(), d->getInputLatencyInSamples(), d->getOutputLatencyInSamples());
    CHECK (counter.blocks.load() > least && counter.blocks.load() < most);
    CHECK_EQ (counter.wrongSize.load(), 0);
    CHECK_EQ (counter.starts.load(), 1);
    CHECK_EQ (counter.stops.load(), 1);
    CHECK_EQ (counter.ins.load(), 2);
    CHECK_EQ (counter.outs.load(), 2);
    CHECK_EQ (d->getCurrentSampleRate(), 48000.0);
    CHECK_EQ (d->getCurrentBufferSizeSamples(), 256);
    const auto line = "latency " + std::to_string (d->getInputLatencyInSamples()) + " in, " + std::to_string (d->getOutputLatencyInSamples())
                      + " out; " + std::to_string (d->getCurrentBitDepth()) + " bits; on " + text (d->getActiveInputChannels()) + " in, "
                      + text (d->getActiveOutputChannels()) + " out";
    d->close();
    CHECK (! d->isOpen());
    return line;
}

// Kalibre's line held to JUCE's: kept for this system, JUCE's own while it's here.
void sameAsJuce (const kf::String& keptName, const std::string& ours, const std::vector<std::string>& juceLive)
{
    const auto kept = refs::juceWordsOnThisSystem (keptName, juceLive);
    std::printf ("  Kalibre's: %s\n", ours.c_str());
    CHECK_EQ (kept.size(), (size_t) 1);
    if (kept.size() == 1)
    {
        if (kept[0] != ours) std::printf ("  JUCE's:    %s\n", kept[0].c_str());
        CHECK_EQ (kept[0], ours);
    }
}

std::unique_ptr<kf::audio::DeviceType> ownKind (const char* name)
{
    for (auto& t : owndevices::makeTypes())
        if (t->getTypeName() == name) return std::move (t);
    return nullptr;
}
} // namespace

//==============================================================================
#if KF_HAS_ALSA
namespace
{
// ALSA's own configuration, and a test device: a "null" one (plays into nothing,
// records silence), listed as a card's would be. Undone when it goes.
struct AlsaTestDevice
{
    kf::File conf;       // in Kalibre's own folders (an API move: kf::folders gives kf::File, 0199 layer 7)
    kf::String before;
    bool had = false;
    AlsaTestDevice()
    {
        conf = kf::folders::support().getChildFile ("tests").getChildFile ("alsa-test.conf");
        conf.getParentDirectory().createDirectory();
        conf.replaceWithText ("pcm.kalibretest {\n    type null\n    hint {\n        show on\n        description \"Kalibre Test Device\"\n    }\n}\n");
        if (const char* v = std::getenv ("ALSA_CONFIG_PATH")) { had = true; before = v; }
        const kf::String path = kf::String (snd_config_topdir()) + "/alsa.conf:" + conf.getFullPathName();
        setenv ("ALSA_CONFIG_PATH", path.toRawUTF8(), 1);
        kf::alsa::reloadConfig();
    }
    ~AlsaTestDevice()
    {
        if (had) setenv ("ALSA_CONFIG_PATH", before.toRawUTF8(), 1);
        else unsetenv ("ALSA_CONFIG_PATH");
        kf::alsa::reloadConfig();
        conf.deleteFile();
    }
    static constexpr const char* name = "Kalibre Test Device";
};
} // namespace

TEST ("devices (0193, layer 6): Kalibre's own ALSA lists Linux's devices as JUCE's does: names, ids, channels, sample rates, buffer sizes")
{
    AlsaTestDevice device;
    auto mine = ownKind (owndevices::alsaTypeName);
    CHECK (mine != nullptr);
    if (mine == nullptr) return;
   #if KALIBRE_TESTS_ASK_JUCE
    std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_ALSA());
    CHECK (theirs != nullptr);
    compareListings (*mine, theirs.get(), AlsaTestDevice::name, "devices/alsa-listed");
   #else
    compareListings (*mine, nullptr, AlsaTestDevice::name, "devices/alsa-listed");
   #endif
    CHECK (has (mine->getDeviceNames (false), AlsaTestDevice::name));
    CHECK (has (mine->getDeviceNames (true), AlsaTestDevice::name));
    CHECK_EQ (owndevices::ownTypeFor ("ALSA"), String (owndevices::alsaTypeName));
}

TEST ("devices (0193, layer 6): Kalibre's own ALSA plays an output and an input together: blocks of the size asked, the same latency and format as JUCE's")
{
    AlsaTestDevice device;
    auto mine = ownKind (owndevices::alsaTypeName);
    if (mine == nullptr) { CHECK (false); return; }
    mine->scanForDevices();
    // The null device isn't timed (it takes blocks as fast as they come): at least a few.
    const auto ours = played<Counter> (*mine, AlsaTestDevice::name, AlsaTestDevice::name, two(), 300, 5, 1 << 30);
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_ALSA());
    if (theirs == nullptr) { CHECK (false); return; }
    theirs->scanForDevices();
    juces.push_back (played<JuceCounter> (*theirs, AlsaTestDevice::name, AlsaTestDevice::name, juceTwo(), 300, 5, 1 << 30));
   #endif
    sameAsJuce ("devices/alsa-played", ours, juces);
}

TEST ("devices (0193, layer 6): with KALIBRE_OWN_DEVICES on Linux, the device manager plays through Kalibre's own ALSA in place of JUCE's")
{
    AlsaTestDevice device;
    kf::audio::DeviceManager dm;   // Kalibre's own (JUCE's ported: an API move)
    for (auto& t : owndevices::makeTypes()) dm.addAudioDeviceType (std::move (t));
    dm.initialise (0, 2, nullptr, false);   // whatever's found first (CI has no card)
    dm.setCurrentAudioDeviceType (owndevices::ownTypeFor ("ALSA"), true);
    CHECK (dm.getCurrentDeviceTypeObject() != nullptr);
    if (dm.getCurrentDeviceTypeObject() == nullptr) return;
    dm.getCurrentDeviceTypeObject()->scanForDevices();
    auto setup = dm.getAudioDeviceSetup();
    setup.outputDeviceName = AlsaTestDevice::name;
    setup.inputDeviceName = {};
    setup.sampleRate = 48000;
    setup.bufferSize = 256;
    CHECK (dm.setAudioDeviceSetup (setup, true).isEmpty());
    CHECK (dm.getCurrentAudioDevice() != nullptr);
    if (dm.getCurrentAudioDevice() == nullptr) return;
    CHECK_EQ (dm.getCurrentAudioDevice()->getTypeName(), String (owndevices::alsaTypeName));
    Counter counter;
    dm.addAudioCallback (&counter);
    kf::Thread::sleep (300);
    dm.removeAudioCallback (&counter);
    std::printf ("  %s: %d blocks\n", dm.getCurrentAudioDevice()->getName().toRawUTF8(), counter.blocks.load());
    CHECK (counter.blocks.load() > 5);
    dm.closeAudioDevice();
}
#endif

//==============================================================================
namespace
{
// A JACK server of its own, by a name of its own (so a musician's own server isn't
// touched), with the dummy driver: 2 in, 2 out, 48 kHz, 256 samples, timed.
struct JackTestServer
{
    kf::ChildProcess jackd;
    String name = "kalibretest" + String ((int) getpid());
    bool running = false;
    String before;
    bool had = false;
    JackTestServer()
    {
        if (! kf::jack::available()) { std::printf ("  JACK's library isn't installed: nothing to test\n"); return; }
        if (const char* v = std::getenv ("JACK_DEFAULT_SERVER")) { had = true; before = v; }
        setenv ("JACK_DEFAULT_SERVER", name.toRawUTF8(), 1);
        setenv ("JACK_NO_AUDIO_RESERVATION", "1", 1);
        if (std::system ("command -v jackd > /dev/null 2>&1") != 0
            || ! jackd.start (std::vector<String> { "jackd", "-n", name, "-r", "-d", "dummy", "-r", "48000", "-p", "256", "-C", "2", "-P", "2" }, 0))
        {
            std::printf ("  jackd isn't installed (the jackd2 package): nothing to test\n");
            return;
        }
        for (int t = 0; t < 5000 && ! running; t += 50)
        {
            const auto l = kf::jack::list();
            running = std::find (l.outputs.begin(), l.outputs.end(), "system") != l.outputs.end();
            if (! running) kf::Thread::sleep (50);
        }
        if (! running) std::printf ("  jackd didn't start\n");
    }
    void stop() { if (jackd.isRunning()) jackd.kill(); jackd.waitForProcessToFinish (5000); }
    ~JackTestServer()
    {
        stop();
        if (had) setenv ("JACK_DEFAULT_SERVER", before.toRawUTF8(), 1);
        else unsetenv ("JACK_DEFAULT_SERVER");
    }
};
} // namespace

TEST ("devices (0193, layer 6): Kalibre's own JACK lists JACK's clients as JUCE's does: each one's ports its channels, the server's rate and buffer size")
{
    JackTestServer server;
    if (! server.running) return;
    auto mine = ownKind (owndevices::jackTypeName);
    CHECK (mine != nullptr);
    if (mine == nullptr) return;
   #if KALIBRE_TESTS_ASK_JUCE
    std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_JACK());
    CHECK (theirs != nullptr);
    compareListings (*mine, theirs.get(), "system", "devices/jack-listed");
   #else
    compareListings (*mine, nullptr, "system", "devices/jack-listed");
   #endif
    CHECK (has (mine->getDeviceNames (false), "system"));
    CHECK_EQ (owndevices::ownTypeFor ("JACK"), String (owndevices::jackTypeName));
}

TEST ("devices (0193, layer 6): Kalibre's own JACK plays in JACK's own callback: on time, the channels chosen connected, latency as JUCE's")
{
    JackTestServer server;
    if (! server.running) return;
    auto mine = ownKind (owndevices::jackTypeName);
    if (mine == nullptr) { CHECK (false); return; }
    mine->scanForDevices();
    // A second at 48 kHz in blocks of 256: about 187.
    const auto ours = played<Counter> (*mine, "system", "system", two(), 1000, 187 / 2, 187 * 3 / 2);
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_JACK());
    if (theirs == nullptr) { CHECK (false); return; }
    theirs->scanForDevices();
    juces.push_back (played<JuceCounter> (*theirs, "system", "system", juceTwo(), 1000, 187 / 2, 187 * 3 / 2));
   #endif
    sameAsJuce ("devices/jack-played", ours, juces);
}

TEST ("devices (0193, layer 6): when the JACK server stops while Kalibre's own plays, it goes quiet and says so, and nothing crashes")
{
    JackTestServer server;
    if (! server.running) return;
    auto mine = ownKind (owndevices::jackTypeName);
    if (mine == nullptr) { CHECK (false); return; }
    mine->scanForDevices();
    auto d = mine->createDevice ("system", {});
    CHECK (d != nullptr);
    if (d == nullptr) return;
    CHECK (d->open ({}, two(), 48000, 256).isEmpty());
    Counter counter;
    d->start (&counter);
    kf::Thread::sleep (300);
    CHECK (counter.blocks.load() > 0);
    server.stop();
    CHECK (turnUntil ([&] { return counter.stops.load() > 0; }));
    std::printf ("  %d blocks, then told %d time(s), stopped %d time(s)\n", counter.blocks.load(), counter.errors.load(), counter.stops.load());
    CHECK_EQ (counter.errors.load(), 1);
    CHECK (! d->isPlaying());
    d->close();
    d.reset();   // gone without touching the dead server
}
#endif
