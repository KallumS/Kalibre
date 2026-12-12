// Kalibre's own audio devices (decision 0193, layer 6 of stage 2): the Mac's
// CoreAudio through kf::coreaudio, beside JUCE's. The devices are the
// computer's own: on a machine with none (some CI runners) these say so and
// check what they can. Nothing is heard: silence is played.
#include "Check.h"
#include "OwnAudioDevice.h"
#include "OwnMidi.h"

#if JUCE_MAC
#include "CoreAudio.h"
#include "CoreMidi.h"

#include <CoreAudio/CoreAudio.h>
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <thread>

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
} // namespace

TEST ("devices (0193, layer 6): Kalibre's own CoreAudio lists the Mac's devices as JUCE's does: names, each channel's name, sample rates, buffer sizes")
{
    std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_CoreAudio());
    auto mine = owndevices::makeType();
    CHECK (mine != nullptr);
    if (mine == nullptr) return;
    theirs->scanForDevices();
    mine->scanForDevices();
    for (bool inputs : { false, true })
    {
        const auto a = theirs->getDeviceNames (inputs), b = mine->getDeviceNames (inputs);
        std::printf ("  %s: JUCE's %d, Kalibre's %d\n", inputs ? "inputs" : "outputs", a.size(), b.size());
        CHECK (a == b);
        if (a != b) std::printf ("    JUCE's: %s\n    Kalibre's: %s\n", join (a).toRawUTF8(), join (b).toRawUTF8());
        CHECK_EQ (mine->getDefaultDeviceIndex (inputs), theirs->getDefaultDeviceIndex (inputs));
        for (const auto& name : a)
        {
            std::unique_ptr<AudioIODevice> t (inputs ? theirs->createDevice ({}, name) : theirs->createDevice (name, {}));
            std::unique_ptr<AudioIODevice> m (inputs ? mine->createDevice ({}, name) : mine->createDevice (name, {}));
            CHECK (t != nullptr && m != nullptr);
            if (t == nullptr || m == nullptr) continue;
            const auto tc = inputs ? t->getInputChannelNames() : t->getOutputChannelNames();
            const auto mc = inputs ? m->getInputChannelNames() : m->getOutputChannelNames();
            const bool same = tc == mc && t->getAvailableSampleRates() == m->getAvailableSampleRates()
                              && t->getAvailableBufferSizes() == m->getAvailableBufferSizes()
                              && t->getDefaultBufferSize() == m->getDefaultBufferSize();
            std::printf ("    %s: %d channels, rates %s, sizes %s%s\n", name.toRawUTF8(), mc.size(),
                         join (m->getAvailableSampleRates()).toRawUTF8(), join (m->getAvailableBufferSizes()).toRawUTF8(), same ? "" : "  DIFFERENT");
            if (! same)
                std::printf ("      JUCE's: [%s] rates %s sizes %s default %d\n      Kalibre's: [%s] default %d\n",
                             join (tc).toRawUTF8(), join (t->getAvailableSampleRates()).toRawUTF8(), join (t->getAvailableBufferSizes()).toRawUTF8(),
                             t->getDefaultBufferSize(), join (mc).toRawUTF8(), m->getDefaultBufferSize());
            CHECK (tc == mc);
            CHECK (t->getAvailableSampleRates() == m->getAvailableSampleRates());
            CHECK (t->getAvailableBufferSizes() == m->getAvailableBufferSizes());
            CHECK_EQ (t->getDefaultBufferSize(), m->getDefaultBufferSize());
        }
    }
}

TEST ("devices (0193, layer 6): an output and an input on different devices, as Kalibre's own joins them: the same channels, rates and sizes as JUCE's")
{
    std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_CoreAudio());
    auto mine = owndevices::makeType();
    theirs->scanForDevices();
    mine->scanForDevices();
    const auto outs = mine->getDeviceNames (false), ins = mine->getDeviceNames (true);
    int pairs = 0;
    for (const auto& o : outs)
        for (const auto& i : ins)
        {
            // A device with no name is one being made or taken away (JUCE's own private one,
            // from a test before): not one to compare.
            if (o.isEmpty() || i.isEmpty()) continue;
            std::unique_ptr<AudioIODevice> t (theirs->createDevice (o, i)), m (mine->createDevice (o, i));
            CHECK (t != nullptr && m != nullptr);
            if (t == nullptr || m == nullptr) continue;
            ++pairs;
            const bool same = t->getOutputChannelNames() == m->getOutputChannelNames() && t->getInputChannelNames() == m->getInputChannelNames()
                              && t->getAvailableSampleRates() == m->getAvailableSampleRates() && t->getAvailableBufferSizes() == m->getAvailableBufferSizes()
                              && t->getDefaultBufferSize() == m->getDefaultBufferSize();
            std::printf ("  %s with %s: %d out, %d in, rates %s, sizes %s%s\n", o.toRawUTF8(), i.toRawUTF8(), m->getOutputChannelNames().size(),
                         m->getInputChannelNames().size(), join (m->getAvailableSampleRates()).toRawUTF8(), join (m->getAvailableBufferSizes()).toRawUTF8(), same ? "" : "  DIFFERENT");
            if (! same)
                std::printf ("    JUCE's: out [%s] in [%s] rates %s sizes %s default %d\n", join (t->getOutputChannelNames()).toRawUTF8(), join (t->getInputChannelNames()).toRawUTF8(),
                             join (t->getAvailableSampleRates()).toRawUTF8(), join (t->getAvailableBufferSizes()).toRawUTF8(), t->getDefaultBufferSize());
            CHECK (t->getOutputChannelNames() == m->getOutputChannelNames());
            CHECK (t->getInputChannelNames() == m->getInputChannelNames());
            CHECK (t->getAvailableSampleRates() == m->getAvailableSampleRates());
            CHECK (t->getAvailableBufferSizes() == m->getAvailableBufferSizes());
            CHECK_EQ (t->getDefaultBufferSize(), m->getDefaultBufferSize());
        }
    if (pairs == 0) std::printf ("  no output and input on this machine\n");
}

namespace
{
struct Counter final : public AudioIODeviceCallback
{
    std::atomic<int> blocks { 0 }, wrongSize { 0 }, started { 0 }, stopped { 0 }, outs { -1 };
    int expected = 0;
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* o, int numOuts, int n, const AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < numOuts; ++c) FloatVectorOperations::clear (o[c], n);   // silence
        if (n != expected) wrongSize.fetch_add (1);
        outs = numOuts;
        blocks.fetch_add (1);
    }
    void audioDeviceAboutToStart (AudioIODevice* d) override { expected = d->getCurrentBufferSizeSamples(); started.fetch_add (1); }
    void audioDeviceStopped() override { stopped.fetch_add (1); }
};
} // namespace

TEST ("devices (0193, layer 6): Kalibre's own CoreAudio plays the Mac's chosen output: blocks of the size asked, on time, its workgroup handed on, its latency as JUCE reports it")
{
    std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_CoreAudio());
    auto mine = owndevices::makeType();
    theirs->scanForDevices();
    mine->scanForDevices();
    const auto names = mine->getDeviceNames (false);
    if (names.isEmpty()) { std::printf ("  no output device on this machine: nothing to play\n"); return; }
    const auto name = names[mine->getDefaultDeviceIndex (false)];
    std::unique_ptr<AudioIODevice> m (mine->createDevice (name, {}));
    CHECK (m != nullptr);
    if (m == nullptr) return;
    const int size = m->getAvailableBufferSizes().contains (256) ? 256 : m->getDefaultBufferSize();
    // At the rate it runs at now: nothing the musician has set is changed.
    double rate = 0;
    for (auto& d : kf::coreaudio::devices()) if (String::fromUTF8 (d.name.c_str()) == name || name.startsWith (String::fromUTF8 (d.name.c_str()) + " (")) rate = d.rate;
    const auto error = m->open ({}, 3, rate, size);
    CHECK (error.isEmpty());
    if (error.isNotEmpty()) { std::printf ("  %s: %s\n", name.toRawUTF8(), error.toRawUTF8()); return; }
    Counter counter;
    m->start (&counter);
    const double seconds = 1.0;
    Thread::sleep ((int) (seconds * 1000));
    m->stop();
    const int blocks = counter.blocks.load();
    const double expected = seconds * m->getCurrentSampleRate() / m->getCurrentBufferSizeSamples();
    std::printf ("  %s at %.0f Hz, %d samples: %d blocks in %.1f s (about %.0f expected), %d of another size, latency %d out\n", name.toRawUTF8(),
                 m->getCurrentSampleRate(), m->getCurrentBufferSizeSamples(), blocks, seconds, expected, counter.wrongSize.load(), m->getOutputLatencyInSamples());
    CHECK_EQ (counter.started.load(), 1);
    CHECK_EQ (counter.stopped.load(), 1);
    CHECK_EQ (m->getCurrentBufferSizeSamples(), size);
    CHECK (blocks > expected * 0.7 && blocks < expected * 1.3);
    CHECK_EQ (counter.wrongSize.load(), 0);
    CHECK_EQ (counter.outs.load(), jmin (2, m->getOutputChannelNames().size()));
    CHECK (m->getWorkgroup());   // the graph's workers join it (0078)
    const int ownLatency = m->getOutputLatencyInSamples();
    m->close();
    CHECK (! m->isOpen());

    // JUCE's, opened the same way: the same latency, so the playhead and recording line up as before.
    std::unique_ptr<AudioIODevice> t (theirs->createDevice (name, {}));
    if (t != nullptr && t->open ({}, 3, rate, size).isEmpty())
    {
        std::printf ("  JUCE's latency %d, Kalibre's %d\n", t->getOutputLatencyInSamples(), ownLatency);
        CHECK_EQ (t->getOutputLatencyInSamples(), ownLatency);
        t->close();
    }
}

TEST ("devices (0193, layer 6): with KALIBRE_OWN_DEVICES the device manager plays through Kalibre's own CoreAudio, its settings kept in Audio.xml as JUCE's are")
{
    AudioDeviceManager dm;
    dm.addAudioDeviceType (owndevices::makeType());
    dm.setCurrentAudioDeviceType (owndevices::typeName, true);
    CHECK_EQ (dm.getCurrentAudioDeviceType(), String (owndevices::typeName));
    auto* type = dm.getCurrentDeviceTypeObject();
    CHECK (type != nullptr);
    if (type == nullptr) return;
    type->scanForDevices();
    if (type->getDeviceNames (false).isEmpty()) { std::printf ("  no output device on this machine\n"); return; }
    const auto error = dm.initialise (0, 2, nullptr, true, {}, nullptr);
    CHECK (error.isEmpty());
    auto* d = dm.getCurrentAudioDevice();
    CHECK (d != nullptr);
    if (d == nullptr) return;
    CHECK_EQ (d->getTypeName(), String (owndevices::typeName));
    Counter counter;
    dm.addAudioCallback (&counter);
    Thread::sleep (500);
    dm.removeAudioCallback (&counter);
    std::printf ("  %s: %d blocks in half a second\n", d->getName().toRawUTF8(), counter.blocks.load());
    CHECK (counter.blocks.load() > 0);
    std::unique_ptr<XmlElement> saved (dm.createStateXml());
    if (saved != nullptr) CHECK_EQ (saved->getStringAttribute ("deviceType"), String (owndevices::typeName));
    dm.closeAudioDevice();
}
TEST ("devices (0193, layer 6): an output and an input on different devices open joined in a private aggregate device, gone again once closed; latencies as JUCE's")
{
    std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_CoreAudio());
    auto mine = owndevices::makeType();
    theirs->scanForDevices();
    mine->scanForDevices();
    const auto outs = mine->getDeviceNames (false), ins = mine->getDeviceNames (true);
    String o, i;
    for (auto& a : outs) for (auto& b : ins) if (o.isEmpty() && a != b) { o = a; i = b; }
    if (o.isEmpty()) { std::printf ("  no output and input on different devices here\n"); return; }
    auto privateOnes = []
    {
        int n = 0;   // the system's whole list, Kalibre's private ones included
        AudioObjectPropertyAddress a { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        UInt32 size = 0;
        AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &a, 0, nullptr, &size);
        std::vector<AudioObjectID> ids (size / sizeof (AudioObjectID));
        AudioObjectGetPropertyData (kAudioObjectSystemObject, &a, 0, nullptr, &size, ids.data());
        for (auto id : ids)
        {
            CFStringRef name = nullptr;
            UInt32 s = sizeof (name);
            AudioObjectPropertyAddress na { kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            if (AudioObjectGetPropertyData (id, &na, 0, nullptr, &s, &name) == noErr && name != nullptr)
            {
                if (String::fromCFString (name).startsWith (kf::coreaudio::privatePrefix)) ++n;
                CFRelease (name);
            }
        }
        return n;
    };
    const int before = privateOnes();
    std::unique_ptr<AudioIODevice> m (mine->createDevice (o, i));
    const auto error = m->open (1, 3, 0, 256);
    CHECK (error.isEmpty());
    if (error.isNotEmpty()) { std::printf ("  %s\n", error.toRawUTF8()); return; }
    std::printf ("  %s with %s joined: %d in, %d out active, at %.0f Hz, %d samples, latency %d in, %d out\n", o.toRawUTF8(), i.toRawUTF8(),
                 m->getActiveInputChannels().countNumberOfSetBits(), m->getActiveOutputChannels().countNumberOfSetBits(),
                 m->getCurrentSampleRate(), m->getCurrentBufferSizeSamples(), m->getInputLatencyInSamples(), m->getOutputLatencyInSamples());
    CHECK_EQ (privateOnes(), before + 1);
    CHECK_EQ (m->getActiveInputChannels().countNumberOfSetBits(), 1);
    CHECK_EQ (m->getActiveOutputChannels().countNumberOfSetBits(), jmin (2, m->getOutputChannelNames().size()));
    CHECK_EQ (m->getCurrentBufferSizeSamples(), 256);
    // Playing it uses the microphone, which macOS asks the musician to allow: only when asked for.
    if (String (std::getenv ("KALIBRE_TEST_INPUTS") != nullptr ? std::getenv ("KALIBRE_TEST_INPUTS") : "") == "on")
    {
        struct InCounter final : public AudioIODeviceCallback
        {
            std::atomic<int> blocks { 0 }, ins { -1 }, outs { -1 };
            void audioDeviceIOCallbackWithContext (const float* const*, int numIns, float* const* o, int numOuts, int n, const AudioIODeviceCallbackContext&) override
            {
                for (int c = 0; c < numOuts; ++c) FloatVectorOperations::clear (o[c], n);
                ins = numIns;
                outs = numOuts;
                blocks.fetch_add (1);
            }
            void audioDeviceAboutToStart (AudioIODevice*) override {}
            void audioDeviceStopped() override {}
        } counter;
        m->start (&counter);
        Thread::sleep (500);
        m->stop();
        std::printf ("  played joined: %d blocks, %d in, %d out\n", counter.blocks.load(), counter.ins.load(), counter.outs.load());
        CHECK (counter.blocks.load() > 0);
        CHECK_EQ (counter.ins.load(), 1);
    }
    const int ownIn = m->getInputLatencyInSamples(), ownOut = m->getOutputLatencyInSamples();
    const double rate = m->getCurrentSampleRate();
    m->close();
    m.reset();
    for (int k = 0; k < 100 && privateOnes() != before; ++k) Thread::sleep (10);   // the Mac takes it away a moment later
    CHECK_EQ (privateOnes(), before);   // taken away again
    std::unique_ptr<AudioIODevice> t (theirs->createDevice (o, i));
    if (t != nullptr && t->open (1, 3, rate, 256).isEmpty())
    {
        std::printf ("  JUCE's latency %d in, %d out\n", t->getInputLatencyInSamples(), t->getOutputLatencyInSamples());
        CHECK_EQ (t->getInputLatencyInSamples(), ownIn);
        CHECK_EQ (t->getOutputLatencyInSamples(), ownOut);
        t->close();
    }
}
namespace
{
// A device that can be unplugged on purpose: a private aggregate of the Mac's chosen
// output alone (only this process sees it; nothing changes for the musician).
struct TestDevice
{
    static constexpr const char* name = "Kalibre Test Device";
    AudioObjectID id = 0;
    TestDevice()
    {
        const auto out = kf::coreaudio::defaultOutput();
        if (out == 0) return;
        CFStringRef uid = nullptr;
        UInt32 size = sizeof (uid);
        AudioObjectPropertyAddress a { kAudioDevicePropertyDeviceUID, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        if (AudioObjectGetPropertyData (out, &a, 0, nullptr, &size, &uid) != noErr || uid == nullptr) return;
        auto sub = CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue (sub, CFSTR (kAudioSubDeviceUIDKey), uid);
        auto subs = CFArrayCreateMutable (nullptr, 0, &kCFTypeArrayCallBacks);
        CFArrayAppendValue (subs, sub);
        auto d = CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue (d, CFSTR (kAudioAggregateDeviceNameKey), CFStringCreateWithCString (nullptr, name, kCFStringEncodingUTF8));
        CFDictionarySetValue (d, CFSTR (kAudioAggregateDeviceUIDKey), CFSTR ("com.kalibre.tests.unpluggable"));
        CFDictionarySetValue (d, CFSTR (kAudioAggregateDeviceMasterSubDeviceKey), uid);
        int one = 1;
        CFDictionarySetValue (d, CFSTR (kAudioAggregateDeviceIsPrivateKey), CFNumberCreate (nullptr, kCFNumberIntType, &one));
        CFDictionarySetValue (d, CFSTR (kAudioAggregateDeviceSubDeviceListKey), subs);
        AudioHardwareCreateAggregateDevice (d, &id);
        CFRelease (d); CFRelease (subs); CFRelease (sub); CFRelease (uid);
    }
    void unplug() { if (id != 0) AudioHardwareDestroyAggregateDevice (id); id = 0; }
    ~TestDevice() { unplug(); }
};

struct ListWatcher final : public AudioIODeviceType::Listener
{
    std::atomic<int> changes { 0 };
    void audioDeviceListChanged() override { changes.fetch_add (1); }
};

struct Played final : public AudioIODeviceCallback
{
    std::atomic<int> blocks { 0 }, errors { 0 }, starts { 0 }, stops { 0 };
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* o, int numOuts, int n, const AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < numOuts; ++c) FloatVectorOperations::clear (o[c], n);
        blocks.fetch_add (1);
    }
    void audioDeviceAboutToStart (AudioIODevice*) override { starts.fetch_add (1); }
    void audioDeviceStopped() override { stops.fetch_add (1); }
    void audioDeviceError (const String& e) override { std::printf ("    told: %s\n", e.toRawUTF8()); errors.fetch_add (1); }
};

bool turnUntil (std::function<bool()> done, int ms = 3000)
{
    for (int t = 0; t < ms && ! done(); t += 10) MessageManager::getInstance()->runDispatchLoopUntil (10);
    return done();
}
} // namespace

TEST ("devices (0193, layer 6): a device unplugged while playing goes quiet and says so; the list follows it in and out, as JUCE's does")
{
    if (kf::coreaudio::defaultOutput() == 0) { std::printf ("  no output device on this machine\n"); return; }
    auto mine = owndevices::makeType();
    mine->scanForDevices();
    ListWatcher watcher;
    mine->addListener (&watcher);
    TestDevice device;
    CHECK (device.id != 0);
    CHECK (turnUntil ([&] { return mine->getDeviceNames (false).contains (TestDevice::name); }));
    std::printf ("  plugged in: listed after %d change(s)\n", watcher.changes.load());
    CHECK (watcher.changes.load() > 0);
    std::unique_ptr<AudioIODevice> d (mine->createDevice (TestDevice::name, {}));
    CHECK (d != nullptr);
    if (d == nullptr) { mine->removeListener (&watcher); return; }
    CHECK (d->open ({}, 3, 0, 256).isEmpty());
    Played played;
    d->start (&played);
    Thread::sleep (300);
    const int before = played.blocks.load();
    CHECK (before > 0);
    device.unplug();
    CHECK (turnUntil ([&] { return played.errors.load() > 0; }));
    CHECK (! d->isPlaying());
    const int after = played.blocks.load();
    Thread::sleep (200);
    CHECK_EQ (played.blocks.load(), after);   // quiet
    CHECK (turnUntil ([&] { return ! mine->getDeviceNames (false).contains (TestDevice::name); }));
    std::printf ("  unplugged: %d blocks before, told once, taken off the list\n", before);
    d->close();
    mine->removeListener (&watcher);
}

TEST ("devices (0193, layer 6): the device manager playing through Kalibre's own moves to another device when its own is unplugged, as with JUCE's")
{
    if (kf::coreaudio::defaultOutput() == 0) { std::printf ("  no output device on this machine\n"); return; }
    TestDevice device;
    AudioDeviceManager dm;
    dm.addAudioDeviceType (owndevices::makeType());
    dm.setCurrentAudioDeviceType (owndevices::typeName, true);
    dm.getCurrentDeviceTypeObject()->scanForDevices();
    CHECK (turnUntil ([&] { return dm.getCurrentDeviceTypeObject()->getDeviceNames (false).contains (TestDevice::name); }));
    dm.initialise (0, 2, nullptr, false);
    auto setup = dm.getAudioDeviceSetup();
    setup.outputDeviceName = TestDevice::name;
    CHECK (dm.setAudioDeviceSetup (setup, true).isEmpty());
    CHECK (dm.getCurrentAudioDevice() != nullptr && dm.getCurrentAudioDevice()->getName() == TestDevice::name);
    Played played;
    dm.addAudioCallback (&played);
    Thread::sleep (200);
    device.unplug();
    CHECK (turnUntil ([&] { auto* d = dm.getCurrentAudioDevice(); return d != nullptr && d->getName() != TestDevice::name; }));
    const int moved = played.blocks.load();
    Thread::sleep (300);
    std::printf ("  now on %s; %d blocks after moving\n", dm.getCurrentAudioDevice() != nullptr ? dm.getCurrentAudioDevice()->getName().toRawUTF8() : "nothing",
                 played.blocks.load() - moved);
    CHECK (played.blocks.load() > moved);   // playing again, on the other
    dm.removeAudioCallback (&played);
    dm.closeAudioDevice();
}

TEST ("devices (0193, layer 6): another app changing the device's sample rate: Kalibre's own starts again at the new rate, as JUCE's does")
{
    auto mine = owndevices::makeType();
    mine->scanForDevices();
    const auto names = mine->getDeviceNames (false);
    if (names.isEmpty()) { std::printf ("  no output device on this machine\n"); return; }
    std::unique_ptr<AudioIODevice> d (mine->createDevice (names[mine->getDefaultDeviceIndex (false)], {}));
    CHECK (d->open ({}, 3, 0, 256).isEmpty());
    Played played;
    d->start (&played);
    Thread::sleep (200);
    // The musician's own rate isn't changed here: the device is told it was (the Mac's
    // own notice), and starts again at whatever it runs at.
    auto* own = dynamic_cast<AudioIODevice*> (d.get());
    CHECK (own != nullptr);
    owndevices::simulateRateChange (*d);
    CHECK (turnUntil ([&] { return played.starts.load() == 2; }));
    const int restarted = played.blocks.load();
    Thread::sleep (300);
    std::printf ("  started %d times, stopped %d, %d blocks after\n", played.starts.load(), played.stops.load(), played.blocks.load() - restarted);
    CHECK_EQ (played.stops.load(), 1);
    CHECK (played.blocks.load() > restarted);
    CHECK (d->isPlaying());
    d->close();
}
//==============================================================================
// MIDI: kf::coremidi, beside JUCE's.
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

struct JuceHeard final : public MidiInputCallback
{
    Heard heard;
    void handleIncomingMidiMessage (MidiInput*, const MidiMessage& m) override { heard.add (m.getRawData(), m.getRawDataSize()); }
};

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

String show (const Bytes& b)
{
    String s;
    for (size_t i = 0; i < b.size() && i < 8; ++i) s << String::toHexString ((int) b[i]) << " ";
    if (b.size() > 8) s << "… (" << (int) b.size() << " bytes)";
    return s.trimEnd();
}

std::vector<std::pair<String, String>> sorted (const Array<MidiDeviceInfo>& a)
{
    std::vector<std::pair<String, String>> v;
    for (auto& d : a) v.push_back ({ d.name, d.identifier });
    std::sort (v.begin(), v.end());
    return v;
}

std::vector<std::pair<String, String>> sorted (const std::vector<kf::coremidi::Port>& a)
{
    std::vector<std::pair<String, String>> v;
    for (auto& d : a) v.push_back ({ String::fromUTF8 (d.name.c_str()), String::fromUTF8 (d.identifier.c_str()) });
    std::sort (v.begin(), v.end());
    return v;
}
} // namespace

TEST ("MIDI devices (0193, layer 6): Kalibre's own CoreMIDI lists the Mac's MIDI ports with JUCE's names and identifiers (kept in songs)")
{
    namespace cm = kf::coremidi;
    cm::VirtualSource source ("Kalibre Test Keyboard");
    cm::VirtualDestination destination ("Kalibre Test Synth", [] (const std::uint8_t*, int, double) {});
    MessageManager::getInstance()->runDispatchLoopUntil (300);
    for (bool inputs : { true, false })
    {
        const auto theirs = sorted (inputs ? MidiInput::getAvailableDevices() : MidiOutput::getAvailableDevices());
        const auto mine = sorted (inputs ? cm::sources() : cm::destinations());
        std::printf ("  %s: JUCE's %d, Kalibre's %d\n", inputs ? "inputs" : "outputs", (int) theirs.size(), (int) mine.size());
        for (auto& [n, id] : mine) std::printf ("    %s  [%s]%s\n", n.toRawUTF8(), id.toRawUTF8(), std::find (theirs.begin(), theirs.end(), std::make_pair (n, id)) == theirs.end() ? "  NOT JUCE'S" : "");
        for (auto& [n, id] : theirs) if (std::find (mine.begin(), mine.end(), std::make_pair (n, id)) == mine.end()) std::printf ("    JUCE's only: %s [%s]\n", n.toRawUTF8(), id.toRawUTF8());
        CHECK (theirs == mine);
    }
}

TEST ("MIDI devices (0193, layer 6): Kalibre's own CoreMIDI hears a source's every message whole, long system exclusive too, as JUCE's input does")
{
    namespace cm = kf::coremidi;
    cm::VirtualSource source ("Kalibre Test Keyboard");
    auto listedByJuce = [&]
    {
        for (auto& d : MidiInput::getAvailableDevices()) if (d.identifier == String (source.identifier().c_str())) return true;
        return false;
    };
    for (int t = 0; t < 3000 && ! listedByJuce(); t += 10) MessageManager::getInstance()->runDispatchLoopUntil (10);
    Heard mine;
    cm::Input in;
    const auto error = in.open (source.identifier(), [&] (const std::uint8_t* b, int n, double) { mine.add (b, n); });
    CHECK (error.empty());
    JuceHeard theirs;
    auto juceIn = MidiInput::openDevice (String (source.identifier().c_str()), &theirs);
    CHECK (juceIn != nullptr);
    if (juceIn) juceIn->start();
    const auto sent = testMessages();
    for (auto& m : sent) { source.send (m.data(), (int) m.size()); Thread::sleep (2); }
    for (int t = 0; t < 2000 && (mine.count() < sent.size() || theirs.heard.count() < sent.size()); t += 10)
        MessageManager::getInstance()->runDispatchLoopUntil (10);
    std::printf ("  sent %d, Kalibre's heard %d, JUCE's %d\n", (int) sent.size(), (int) mine.count(), (int) theirs.heard.count());
    CHECK_EQ (mine.count(), sent.size());
    for (size_t k = 0; k < std::min (mine.count(), sent.size()); ++k)
        if (mine.messages[k] != sent[k]) { std::printf ("    %d: sent %s, heard %s\n", (int) k, show (sent[k]).toRawUTF8(), show (mine.messages[k]).toRawUTF8()); CHECK (false); }
    if (juceIn) { juceIn->stop(); CHECK (mine.messages == theirs.heard.messages); }
    in.close();
}

TEST ("MIDI devices (0193, layer 6): Kalibre's own CoreMIDI sends whole messages to a destination, now or held until a time")
{
    namespace cm = kf::coremidi;
    Heard heard;
    std::atomic<double> lastAt { 0 };
    cm::VirtualDestination destination ("Kalibre Test Synth", [&] (const std::uint8_t* b, int n, double) { heard.add (b, n); lastAt = cm::now(); });
    MessageManager::getInstance()->runDispatchLoopUntil (200);
    cm::Output out;
    CHECK (out.open (destination.identifier()).empty());
    const auto sent = testMessages();
    Bytes all;
    for (auto& m : sent) all.insert (all.end(), m.begin(), m.end());
    out.send (all.data(), (int) all.size());   // all of them in one call
    for (int t = 0; t < 2000 && heard.count() < sent.size(); t += 10) MessageManager::getInstance()->runDispatchLoopUntil (10);
    CHECK_EQ (heard.count(), sent.size());
    for (size_t k = 0; k < std::min (heard.count(), sent.size()); ++k)
        if (heard.messages[k] != sent[k]) { std::printf ("    %d: sent %s, arrived %s\n", (int) k, show (sent[k]).toRawUTF8(), show (heard.messages[k]).toRawUTF8()); CHECK (false); }
    // Held by CoreMIDI until its time (MIDI clock sent ahead, 0033).
    const double when = cm::now() + 0.1;
    const std::uint8_t clock[] { 0xF8 };
    out.send (clock, 1, when);
    for (int t = 0; t < 2000 && heard.count() < sent.size() + 1; t += 5) MessageManager::getInstance()->runDispatchLoopUntil (5);
    std::printf ("  %d arrived whole; the held clock arrived %.1f ms after its time\n", (int) heard.count() - 1, (lastAt.load() - when) * 1000.0);
    CHECK_EQ (heard.count(), sent.size() + 1);
    CHECK (lastAt.load() > when - 0.002);
    out.close();
}

TEST ("MIDI devices (0193, layer 6): Kalibre's own CoreMIDI is told when a port comes or goes")
{
    namespace cm = kf::coremidi;
    std::atomic<int> told { 0 };
    auto watch = cm::watchPorts ([&] { told.fetch_add (1); });
    {
        cm::VirtualSource source ("Kalibre Test Keyboard 2");
        for (int t = 0; t < 2000 && told.load() == 0; t += 10) MessageManager::getInstance()->runDispatchLoopUntil (10);
        CHECK (told.load() > 0);
    }
    const int before = told.load();
    for (int t = 0; t < 2000 && told.load() == before; t += 10) MessageManager::getInstance()->runDispatchLoopUntil (10);
    std::printf ("  told %d times as a port came and went\n", told.load());
    CHECK (told.load() > before);
}
TEST ("MIDI devices (0193, layer 6): with Kalibre's own, every input is listened to, a keyboard plugged in later too, each message with its port's identifier")
{
    namespace cm = kf::coremidi;
    std::mutex lock;
    std::vector<std::pair<String, MidiMessage>> heard;
    ownmidi::Inputs inputs ([&] (const String& id, const MidiMessage& m) { std::lock_guard<std::mutex> l (lock); heard.push_back ({ id, m }); });
    const int before = inputs.count();
    cm::VirtualSource keyboard ("Kalibre Test Keyboard 3");   // plugged in now
    for (int t = 0; t < 3000 && inputs.count() == before; t += 10) MessageManager::getInstance()->runDispatchLoopUntil (10);
    CHECK_EQ (inputs.count(), before + 1);
    const std::uint8_t note[] { 0x91, 64, 90 };
    keyboard.send (note, 3);
    for (int t = 0; t < 2000; t += 10)
    {
        { std::lock_guard<std::mutex> l (lock); if (! heard.empty()) break; }
        MessageManager::getInstance()->runDispatchLoopUntil (10);
    }
    std::lock_guard<std::mutex> l (lock);
    std::printf ("  listening to %d, then %d; heard %d\n", before, inputs.count(), (int) heard.size());
    CHECK_EQ ((int) heard.size(), 1);
    if (! heard.empty())
    {
        CHECK_EQ (heard[0].first, String (keyboard.identifier().c_str()));
        CHECK (heard[0].second.isNoteOn() && heard[0].second.getNoteNumber() == 64 && heard[0].second.getChannel() == 2);
        // Timed by the Mac's clock, as JUCE's: within a moment of now.
        CHECK (std::abs (heard[0].second.getTimeStamp() - Time::getMillisecondCounterHiRes() * 0.001) < 1.0);
    }
}

TEST ("MIDI devices (0193, layer 6): Kalibre's own output sends a block of MIDI clock each at its own time (sync, 0033), on the same clock as JUCE's")
{
    namespace cm = kf::coremidi;
    CHECK (std::abs (cm::now() * 1000.0 - Time::getMillisecondCounterHiRes()) < 1.0);   // one clock
    std::mutex lock;
    std::vector<double> arrived;
    cm::VirtualDestination gear ("Kalibre Test Drum Machine", [&] (const std::uint8_t* b, int n, double at)
    {
        juce::ignoreUnused (at);   // the time it was meant for: when it really came is what's checked
        if (n == 1 && b[0] == 0xF8) { std::lock_guard<std::mutex> l (lock); arrived.push_back (cm::now()); }
    });
    MessageManager::getInstance()->runDispatchLoopUntil (200);
    auto out = ownmidi::openOutput (String (gear.identifier().c_str()), true);
    CHECK (out != nullptr);
    if (out == nullptr) return;
    MidiBuffer block;
    for (int k = 0; k < 6; ++k) block.addEvent (MidiMessage::midiClock(), k * 960);   // every 20 ms at 48 kHz
    const double startMs = Time::getMillisecondCounterHiRes() + 50.0;
    out->sendBlockOfMessages (block, startMs, 48000.0);
    for (int t = 0; t < 2000; t += 5)
    {
        { std::lock_guard<std::mutex> l (lock); if (arrived.size() == 6) break; }
        MessageManager::getInstance()->runDispatchLoopUntil (5);
    }
    std::lock_guard<std::mutex> l (lock);
    CHECK_EQ ((int) arrived.size(), 6);
    double worst = 0;
    for (size_t k = 0; k < arrived.size(); ++k) worst = jmax (worst, std::abs (arrived[k] * 1000.0 - (startMs + 20.0 * (double) k)));
    std::printf ("  6 clocks, each within %.2f ms of its time\n", worst);
    CHECK (worst < 2.0);
}
#endif
