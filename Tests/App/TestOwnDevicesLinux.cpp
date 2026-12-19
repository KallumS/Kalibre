// Kalibre's own audio devices on Linux (decision 0193, layer 6 of stage 2):
// ALSA through kf::alsa and JACK through kf::jack, beside JUCE's. Each test
// makes its own device, so they run on CI with no sound card: ALSA a "null"
// device of its own (ALSA_CONFIG_PATH, its configuration and one more file),
// JACK a server of its own with the dummy driver (jackd, from the jackd2
// package; without it the JACK tests say so and stop). Nothing is heard.
#include "Check.h"
#include "Threads.h"
#include "Messages.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnAudioDevice.h"
#include "OwnDeviceAsJuce.h"
#include "Folders.h"

#if KF_LINUX
#include "Jack.h"
#if KF_HAS_ALSA
#include "Alsa.h"
#include <alsa/asoundlib.h>
#endif

#include <atomic>
#include <cstdlib>
#include <unistd.h>

using namespace kal;
using namespace juce;

namespace
{
String join (const StringArray& s) { return s.joinIntoString (", "); }
template <typename T> String join (const Array<T>& a)
{
    StringArray s;
    for (auto x : a) s.add (String (x));
    return s.joinIntoString (", ");
}

struct Counter final : public AudioIODeviceCallback
{
    std::atomic<int> blocks { 0 }, wrongSize { 0 }, starts { 0 }, stops { 0 }, errors { 0 }, ins { -1 }, outs { -1 };
    int size = 0;
    void audioDeviceIOCallbackWithContext (const float* const*, int numIns, float* const* o, int numOuts, int n, const AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < numOuts; ++c) FloatVectorOperations::clear (o[c], n);
        if (size > 0 && n != size) wrongSize.fetch_add (1);
        ins = numIns;
        outs = numOuts;
        blocks.fetch_add (1);
    }
    void audioDeviceAboutToStart (AudioIODevice* d) override { size = d->getCurrentBufferSizeSamples(); starts.fetch_add (1); }
    void audioDeviceStopped() override { stops.fetch_add (1); }
    void audioDeviceError (const String& e) override { std::printf ("    told: %s\n", e.toRawUTF8()); errors.fetch_add (1); }
};

bool turnUntil (std::function<bool()> done, int ms = 5000)
{
    for (int t = 0; t < ms && ! done(); t += 10) kf::messages::runDispatchLoopUntil (10);
    return done();
}

// The two kinds' lists and every device's channels, rates and sizes, side by side.
void compareListings (AudioIODeviceType& theirs, AudioIODeviceType& mine)
{
    theirs.scanForDevices();
    mine.scanForDevices();
    for (bool inputs : { false, true })
    {
        const auto t = theirs.getDeviceNames (inputs), m = mine.getDeviceNames (inputs);
        std::printf ("  %s: JUCE's [%s]\n          Kalibre's [%s]\n", inputs ? "inputs" : "outputs", join (t).toRawUTF8(), join (m).toRawUTF8());
        CHECK (t == m);
        CHECK_EQ (theirs.getDefaultDeviceIndex (inputs), mine.getDefaultDeviceIndex (inputs));
        for (auto& name : t)
        {
            std::unique_ptr<AudioIODevice> a (theirs.createDevice (inputs ? String() : name, inputs ? name : String()));
            std::unique_ptr<AudioIODevice> b (mine.createDevice (inputs ? String() : name, inputs ? name : String()));
            CHECK (a != nullptr && b != nullptr);
            if (a == nullptr || b == nullptr) continue;
            const bool same = a->getOutputChannelNames() == b->getOutputChannelNames() && a->getInputChannelNames() == b->getInputChannelNames()
                              && a->getAvailableSampleRates() == b->getAvailableSampleRates() && a->getAvailableBufferSizes() == b->getAvailableBufferSizes()
                              && a->getDefaultBufferSize() == b->getDefaultBufferSize();
            std::printf ("    %s: %d out, %d in, rates %s, default size %d%s\n", name.toRawUTF8(), b->getOutputChannelNames().size(),
                         b->getInputChannelNames().size(), join (b->getAvailableSampleRates()).toRawUTF8(), b->getDefaultBufferSize(), same ? "" : "  DIFFERENT");
            if (! same)
                std::printf ("      JUCE's: %d out, %d in, rates %s, default size %d\n", a->getOutputChannelNames().size(), a->getInputChannelNames().size(),
                             join (a->getAvailableSampleRates()).toRawUTF8(), a->getDefaultBufferSize());
            CHECK (same);
        }
    }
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

std::unique_ptr<AudioIODeviceType> ownKind (const char* name)
{
    for (auto& t : testing::asJuce (owndevices::makeTypes()))
        if (t->getTypeName() == name) return std::move (t);
    return nullptr;
}
} // namespace

TEST ("devices (0193, layer 6): Kalibre's own ALSA lists Linux's devices as JUCE's does: names, ids, channels, sample rates, buffer sizes")
{
    AlsaTestDevice device;
    std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_ALSA());
    auto mine = ownKind (owndevices::alsaTypeName);
    CHECK (theirs != nullptr && mine != nullptr);
    if (theirs == nullptr || mine == nullptr) return;
    compareListings (*theirs, *mine);
    CHECK (mine->getDeviceNames (false).contains (AlsaTestDevice::name));
    CHECK (mine->getDeviceNames (true).contains (AlsaTestDevice::name));
    CHECK_EQ (testing::toJ (owndevices::ownTypeFor ("ALSA")), String (owndevices::alsaTypeName));
}

TEST ("devices (0193, layer 6): Kalibre's own ALSA plays an output and an input together: blocks of the size asked, the same latency and format as JUCE's")
{
    AlsaTestDevice device;
    std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_ALSA());
    auto mine = ownKind (owndevices::alsaTypeName);
    if (theirs == nullptr || mine == nullptr) { CHECK (false); return; }
    theirs->scanForDevices();
    mine->scanForDevices();
    // The null device isn't timed (it takes blocks as fast as they come): at least a few.
    int latencyIn[2] {}, latencyOut[2] {}, bits[2] {};
    BigInteger activeIn[2], activeOut[2];
    int k = 0;
    for (auto* type : { mine.get(), theirs.get() })
    {
        std::unique_ptr<AudioIODevice> d (type->createDevice (AlsaTestDevice::name, AlsaTestDevice::name));
        CHECK (d != nullptr);
        if (d == nullptr) return;
        BigInteger two;
        two.setRange (0, 2, true);
        const auto error = d->open (two, two, 48000, 256);
        std::printf ("  %s: %s\n", type->getTypeName().toRawUTF8(), error.isEmpty() ? "open" : error.toRawUTF8());
        CHECK (error.isEmpty());
        if (error.isNotEmpty()) return;
        Counter counter;
        d->start (&counter);
        kf::Thread::sleep (300);
        d->stop();
        latencyIn[k] = d->getInputLatencyInSamples(); latencyOut[k] = d->getOutputLatencyInSamples(); bits[k] = d->getCurrentBitDepth();
        activeIn[k] = d->getActiveInputChannels(); activeOut[k] = d->getActiveOutputChannels();
        std::printf ("    %.0f Hz, %d samples, %d bits: %d blocks (%d of another size), %d in and %d out given, latency %d in, %d out\n",
                     d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples(), bits[k], counter.blocks.load(), counter.wrongSize.load(),
                     counter.ins.load(), counter.outs.load(), latencyIn[k], latencyOut[k]);
        CHECK (counter.blocks.load() > 5);
        CHECK_EQ (counter.wrongSize.load(), 0);
        CHECK_EQ (counter.starts.load(), 1);
        CHECK_EQ (counter.stops.load(), 1);
        CHECK_EQ (counter.ins.load(), 2);
        CHECK_EQ (counter.outs.load(), 2);
        CHECK_EQ (d->getCurrentSampleRate(), 48000.0);
        CHECK_EQ (d->getCurrentBufferSizeSamples(), 256);
        d->close();
        CHECK (! d->isOpen());
        ++k;
    }
    CHECK_EQ (latencyIn[0], latencyIn[1]);
    CHECK_EQ (latencyOut[0], latencyOut[1]);
    CHECK_EQ (bits[0], bits[1]);
    CHECK (activeIn[0] == activeIn[1]);
    CHECK (activeOut[0] == activeOut[1]);
}

TEST ("devices (0193, layer 6): with KALIBRE_OWN_DEVICES on Linux, the device manager plays through Kalibre's own ALSA in place of JUCE's")
{
    AlsaTestDevice device;
    AudioDeviceManager dm;
    for (auto& t : testing::asJuce (owndevices::makeTypes())) dm.addAudioDeviceType (std::move (t));
    dm.initialise (0, 2, nullptr, false);   // whatever JUCE's finds first (CI has no card)
    dm.setCurrentAudioDeviceType (testing::toJ (owndevices::ownTypeFor ("ALSA")), true);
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
    ChildProcess jackd;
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
            || ! jackd.start (StringArray { "jackd", "-n", name, "-r", "-d", "dummy", "-r", "48000", "-p", "256", "-C", "2", "-P", "2" }, 0))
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

std::unique_ptr<AudioIODeviceType> ownJack()
{
    for (auto& t : testing::asJuce (owndevices::makeTypes()))
        if (t->getTypeName() == owndevices::jackTypeName) return std::move (t);
    return nullptr;
}
} // namespace

TEST ("devices (0193, layer 6): Kalibre's own JACK lists JACK's clients as JUCE's does: each one's ports its channels, the server's rate and buffer size")
{
    JackTestServer server;
    if (! server.running) return;
    std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_JACK());
    auto mine = ownJack();
    CHECK (theirs != nullptr && mine != nullptr);
    if (theirs == nullptr || mine == nullptr) return;
    compareListings (*theirs, *mine);
    CHECK (mine->getDeviceNames (false).contains ("system"));
    CHECK_EQ (testing::toJ (owndevices::ownTypeFor ("JACK")), String (owndevices::jackTypeName));
}

TEST ("devices (0193, layer 6): Kalibre's own JACK plays in JACK's own callback: on time, the channels chosen connected, latency as JUCE's")
{
    JackTestServer server;
    if (! server.running) return;
    std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_JACK());
    auto mine = ownJack();
    if (theirs == nullptr || mine == nullptr) { CHECK (false); return; }
    theirs->scanForDevices();
    mine->scanForDevices();
    int latencyIn[2] {}, latencyOut[2] {};
    BigInteger activeIn[2], activeOut[2];
    int k = 0;
    for (auto* type : { mine.get(), theirs.get() })
    {
        std::unique_ptr<AudioIODevice> d (type->createDevice ("system", "system"));
        CHECK (d != nullptr);
        if (d == nullptr) return;
        BigInteger two;
        two.setRange (0, 2, true);
        const auto error = d->open (two, two, 48000, 256);
        std::printf ("  %s: %s\n", type->getTypeName().toRawUTF8(), error.isEmpty() ? "open" : error.toRawUTF8());
        CHECK (error.isEmpty());
        if (error.isNotEmpty()) return;
        Counter counter;
        d->start (&counter);
        kf::Thread::sleep (1000);
        d->stop();
        latencyIn[k] = d->getInputLatencyInSamples(); latencyOut[k] = d->getOutputLatencyInSamples();
        activeIn[k] = d->getActiveInputChannels(); activeOut[k] = d->getActiveOutputChannels();
        std::printf ("    %.0f Hz, %d samples: %d blocks in a second (about 187), %d of another size, %d in and %d out given, latency %d in, %d out\n",
                     d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples(), counter.blocks.load(), counter.wrongSize.load(),
                     counter.ins.load(), counter.outs.load(), latencyIn[k], latencyOut[k]);
        CHECK (counter.blocks.load() > 187 * 0.5 && counter.blocks.load() < 187 * 1.5);
        CHECK_EQ (counter.wrongSize.load(), 0);
        CHECK_EQ (counter.starts.load(), 1);
        CHECK_EQ (counter.stops.load(), 1);
        CHECK_EQ (counter.ins.load(), 2);
        CHECK_EQ (counter.outs.load(), 2);
        CHECK_EQ (d->getCurrentSampleRate(), 48000.0);
        CHECK_EQ (d->getCurrentBufferSizeSamples(), 256);
        d->close();
        ++k;
    }
    CHECK_EQ (latencyIn[0], latencyIn[1]);
    CHECK_EQ (latencyOut[0], latencyOut[1]);
    CHECK (activeIn[0] == activeIn[1]);
    CHECK (activeOut[0] == activeOut[1]);
}

TEST ("devices (0193, layer 6): when the JACK server stops while Kalibre's own plays, it goes quiet and says so, and nothing crashes")
{
    JackTestServer server;
    if (! server.running) return;
    auto mine = ownJack();
    if (mine == nullptr) { CHECK (false); return; }
    mine->scanForDevices();
    std::unique_ptr<AudioIODevice> d (mine->createDevice ("system", {}));
    CHECK (d != nullptr);
    if (d == nullptr) return;
    BigInteger two;
    two.setRange (0, 2, true);
    CHECK (d->open ({}, two, 48000, 256).isEmpty());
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
