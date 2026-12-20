// Kalibre's own audio devices (decision 0193, layer 6 of stage 2): the Mac's
// CoreAudio through kf::coreaudio, beside JUCE's. The devices are the
// computer's own: on a machine with none (some CI runners) these say so and
// check what they can. Nothing is heard: silence is played.
// The devices are this computer's own, so JUCE's answers can't be kept (0199 layer 7,
// piece 8, step d): while JUCE is here (KALIBRE_TESTS_ASK_JUCE) Kalibre's are held to
// JUCE's CoreAudio, as before; otherwise what's knowable is checked. Kalibre's own are
// driven as themselves, and the device manager is Kalibre's own (JUCE's ported, step for
// step: an API move).
#include "References.h"   // KALIBRE_TESTS_ASK_JUCE
#include "Check.h"
#include "Threads.h"
#include "Messages.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "AudioDevice.h"
#include "DeviceManager.h"
#include "Maths.h"
#include "OwnAudioDevice.h"
#include "OwnMidi.h"
#include "DeviceLines.h"

#if KF_MAC
#include "CoreAudio.h"
#include "CoreMidi.h"

#include <CoreAudio/CoreAudio.h>
#include <os/object.h>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace kal;
using kf::String;

using namespace kal::testing::deviceLines;

TEST ("devices (0193, layer 6): Kalibre's own CoreAudio lists the Mac's devices as JUCE's does: names, each channel's name, sample rates, buffer sizes")
{
    auto mine = owndevices::makeType();
    CHECK (mine != nullptr);
    if (mine == nullptr) return;
    mine->scanForDevices();
   #if KALIBRE_TESTS_ASK_JUCE
    std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
    theirs->scanForDevices();
   #endif
    for (bool inputs : { false, true })
    {
        const auto b = listed (*mine, inputs);
        std::printf ("  %s: Kalibre's %d\n", inputs ? "inputs" : "outputs", (int) mine->getDeviceNames (inputs).size());
        for (auto& l : b) std::printf ("    %s\n", l.c_str());
       #if KALIBRE_TESTS_ASK_JUCE
        const auto a = listed (*theirs, inputs);
        CHECK_EQ (a.size(), b.size());
        for (size_t k = 0; k < std::min (a.size(), b.size()); ++k)
            if (a[k] != b[k]) { std::printf ("    DIFFERENT: JUCE's %s\n", a[k].c_str()); CHECK (false); }
       #endif
        // What's knowable without JUCE: every device listed is made, with channels, rates
        // and sizes, its default size among them; the default one is on the list.
        const auto names = mine->getDeviceNames (inputs);
        const int def = mine->getDefaultDeviceIndex (inputs);
        CHECK (names.empty() ? def <= 0 : (def >= 0 && def < (int) names.size()));
        for (const auto& name : names)
        {
            auto m = inputs ? mine->createDevice ({}, name) : mine->createDevice (name, {});
            CHECK (m != nullptr);
            if (m == nullptr) continue;
            CHECK (! (inputs ? m->getInputChannelNames() : m->getOutputChannelNames()).empty());
            CHECK (! m->getAvailableSampleRates().empty());
            const auto sizes = m->getAvailableBufferSizes();
            CHECK (sizes.empty() || std::find (sizes.begin(), sizes.end(), m->getDefaultBufferSize()) != sizes.end());
        }
    }
}

TEST ("devices (0193, layer 6): an output and an input on different devices, as Kalibre's own joins them: the same channels, rates and sizes as JUCE's")
{
    auto mine = owndevices::makeType();
    mine->scanForDevices();
   #if KALIBRE_TESTS_ASK_JUCE
    std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
    theirs->scanForDevices();
   #endif
    const auto outs = mine->getDeviceNames (false), ins = mine->getDeviceNames (true);
    int pairs = 0;
    for (const auto& o : outs)
        for (const auto& i : ins)
        {
            // A device with no name is one being made or taken away (JUCE's own private one,
            // from a test before): not one to compare.
            if (o.isEmpty() || i.isEmpty()) continue;
            auto m = mine->createDevice (o, i);
            CHECK (m != nullptr);
            if (m == nullptr) continue;
            ++pairs;
            const auto ours = paired (*mine, o, i);
            std::printf ("  %s with %s: %s\n", o.toRawUTF8(), i.toRawUTF8(), ours.c_str());
           #if KALIBRE_TESTS_ASK_JUCE
            const auto juces = paired (*theirs, toJ (o), toJ (i));
            if (juces != ours) std::printf ("    DIFFERENT: JUCE's %s\n", juces.c_str());
            CHECK_EQ (juces, ours);
           #endif
            CHECK (! m->getOutputChannelNames().empty() && ! m->getInputChannelNames().empty());
            CHECK (! m->getAvailableSampleRates().empty());
        }
    if (pairs == 0) std::printf ("  no output and input on this machine\n");
}

namespace
{
struct Counter final : public kf::audio::DeviceCallback
{
    std::atomic<int> blocks { 0 }, wrongSize { 0 }, started { 0 }, stopped { 0 }, outs { -1 };
    int expected = 0;
    void audioDeviceIOCallback (const float* const*, int, float* const* o, int numOuts, int n) override
    {
        for (int c = 0; c < numOuts; ++c) std::fill_n (o[c], n, 0.0f);   // silence
        if (n != expected) wrongSize.fetch_add (1);
        outs = numOuts;
        blocks.fetch_add (1);
    }
    void audioDeviceAboutToStart (kf::audio::Device* d) override { expected = d->getCurrentBufferSizeSamples(); started.fetch_add (1); }
    void audioDeviceStopped() override { stopped.fetch_add (1); }
};
} // namespace

TEST ("devices (0193, layer 6): a device's buffer sizes are read from it when asked, as JUCE's are, not kept from the scan")
{
    // CI's Mac (Builds of 6fd0671 to 9b583d4, now and then): its virtual
    // sound device's range read 15 to 15 for a moment during the scan, and
    // 15 to 4096 just after. JUCE asks the device each time, so it offered
    // 16 to 4096 and opened at 16; Kalibre's had kept [15] and opened at 15,
    // its latency one sample short of JUCE's.
    for (auto d : kf::coreaudio::devices())
    {
        if (d.outs == 0) continue;
        const auto fresh = d.bufferSizes;
        d.bufferSizes = { 15 };   // what a scan at the wrong moment kept
        CHECK_EQ (kf::coreaudio::bufferSizes (d), fresh);
        CHECK_EQ (kf::coreaudio::defaultBufferSize (d), fresh.empty() ? 512 : kf::limit (fresh.front(), fresh.back(), 512));
    }
}

TEST ("devices (0193, layer 6): Kalibre's own CoreAudio plays the Mac's chosen output: blocks of the size asked, on time, its workgroup handed on, its latency as JUCE reports it")
{
    auto mine = owndevices::makeType();
    mine->scanForDevices();
   #if KALIBRE_TESTS_ASK_JUCE
    std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
    theirs->scanForDevices();
   #endif
    const auto names = mine->getDeviceNames (false);
    if (names.empty()) { std::printf ("  no output device on this machine: nothing to play\n"); return; }
    const auto name = names[(size_t) std::max (0, mine->getDefaultDeviceIndex (false))];
    auto m = mine->createDevice (name, {});
    CHECK (m != nullptr);
    if (m == nullptr) return;
   #if KALIBRE_TESTS_ASK_JUCE
    // CI's virtual device has read 15 to 15 for a moment (the test above; Build 891 again,
    // Kalibre offered [15] and JUCE 16 to 4096): wait, up to 5 s, until both are offered the
    // same sizes, so both open at the same size; and say what each device of the name offers.
    if (std::unique_ptr<juce::AudioIODevice> probe (theirs->createDevice (toJ (name), {})); probe != nullptr)
    {
        for (int i = 0; i < 50 && join (m->getAvailableBufferSizes()) != join (probe->getAvailableBufferSizes()); ++i) kf::Thread::sleep (100);
        std::printf ("  sizes offered at the start: Kalibre's [%s], JUCE's [%s]\n", join (m->getAvailableBufferSizes()).c_str(), join (probe->getAvailableBufferSizes()).c_str());
    }
   #endif
    for (auto& d : kf::coreaudio::devices())
        if (name.startsWith (String (d.name)))
        {
            AudioObjectPropertyAddress a { kAudioDevicePropertyBufferFrameSizeRange, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            AudioValueRange range {};
            UInt32 n = sizeof (range);
            AudioObjectGetPropertyData ((AudioObjectID) d.id, &a, 0, nullptr, &n, &range);
            std::printf ("    device %u \"%s\": %d out, range %.0f to %.0f\n", (unsigned) d.id, d.name.c_str(), d.outs, range.mMinimum, range.mMaximum);
            // What Kalibre's own code reads for it, and whether it's the system's output (Build 897:
            // Kalibre's card offered [15] for 5 s where these said 15 to 4096).
            std::string sizes;
            for (int z : kf::coreaudio::bufferSizes (d)) sizes += std::to_string (z) + " ";
            std::printf ("      Kalibre's reading: [%s]; scanned [%zu sizes]; the default output: %s\n", sizes.c_str(), d.bufferSizes.size(),
                         d.id == kf::coreaudio::defaultOutput() ? "yes" : "no");
        }
    const auto offered = m->getAvailableBufferSizes();
    const int size = std::find (offered.begin(), offered.end(), 256) != offered.end() ? 256 : m->getDefaultBufferSize();
    // At the rate it runs at now: nothing the musician has set is changed.
    double rate = 0;
    for (auto& d : kf::coreaudio::devices()) if (String (d.name) == name || name.startsWith (String (d.name) + " (")) rate = d.rate;
    const auto error = m->open ({}, channels (3), rate, size);
    CHECK (error.isEmpty());
    if (error.isNotEmpty()) { std::printf ("  %s: %s\n", name.toRawUTF8(), error.toRawUTF8()); return; }
    Counter counter;
    m->start (&counter);
    const double seconds = 1.0;
    kf::Thread::sleep ((int) (seconds * 1000));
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
    CHECK_EQ (counter.outs.load(), std::min (2, (int) m->getOutputChannelNames().size()));
    // The graph's workers join it (0078).
    auto* workgroup = m->copyWorkgroup();
    CHECK (workgroup != nullptr);
    if (workgroup != nullptr) os_release (workgroup);
    const int ownLatency = m->getOutputLatencyInSamples();
    m->close();
    CHECK (! m->isOpen());

   #if KALIBRE_TESTS_ASK_JUCE
    // JUCE's, opened the same way: the same latency, so the playhead and recording line up as before.
    std::unique_ptr<juce::AudioIODevice> t (theirs->createDevice (toJ (name), {}));
    const auto theirSizesBefore = t != nullptr ? join (t->getAvailableBufferSizes()) : std::string();
    if (t != nullptr && t->open ({}, 3, rate, size).isEmpty())
    {
        // What each offered, so a different size chosen can be told from a different sum.
        AudioValueRange range {};
        for (auto& d : kf::coreaudio::devices())
            if (String (d.name) == name)
            {
                AudioObjectPropertyAddress a { kAudioDevicePropertyBufferFrameSizeRange, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
                UInt32 n = sizeof (range);
                AudioObjectGetPropertyData ((AudioObjectID) d.id, &a, 0, nullptr, &n, &range);
            }
        std::printf ("  sizes offered: JUCE's [%s] before opening, [%s] open; Kalibre's [%s]; the device's range %.0f to %.0f\n",
                     theirSizesBefore.c_str(), join (t->getAvailableBufferSizes()).c_str(), join (m->getAvailableBufferSizes()).c_str(),
                     range.mMinimum, range.mMaximum);
        std::printf ("  JUCE's latency %d at %d samples, Kalibre's %d at %d\n", t->getOutputLatencyInSamples(), t->getCurrentBufferSizeSamples(), ownLatency, size);
        CHECK_EQ (t->getOutputLatencyInSamples(), ownLatency);
        t->close();
    }
   #else
    // Without JUCE: at least the device's own buffer (JUCE's sum: the device's latency, its
    // safety offset and the buffer).
    CHECK (ownLatency >= size);
   #endif
}

TEST ("devices (0193, layer 6): with KALIBRE_OWN_DEVICES the device manager plays through Kalibre's own CoreAudio, its settings kept in Audio.xml as JUCE's are")
{
    // Kalibre's own device manager (JUCE's ported, step for step: an API move).
    kf::audio::DeviceManager dm;
    dm.addAudioDeviceType (owndevices::makeType());
    dm.setCurrentAudioDeviceType (owndevices::typeName, true);
    CHECK_EQ (dm.getCurrentAudioDeviceType(), String (owndevices::typeName));
    auto* type = dm.getCurrentDeviceTypeObject();
    CHECK (type != nullptr);
    if (type == nullptr) return;
    type->scanForDevices();
    if (type->getDeviceNames (false).empty()) { std::printf ("  no output device on this machine\n"); return; }
    const auto error = dm.initialise (0, 2, nullptr, true);
    CHECK (error.isEmpty());
    auto* d = dm.getCurrentAudioDevice();
    CHECK (d != nullptr);
    if (d == nullptr) return;
    CHECK_EQ (d->getTypeName(), String (owndevices::typeName));
    Counter counter;
    dm.addAudioCallback (&counter);
    kf::Thread::sleep (500);
    dm.removeAudioCallback (&counter);
    std::printf ("  %s: %d blocks in half a second\n", d->getName().toRawUTF8(), counter.blocks.load());
    CHECK (counter.blocks.load() > 0);
    auto saved = dm.createStateXml();
    if (saved != nullptr) CHECK_EQ (saved->getStringAttribute ("deviceType"), String (owndevices::typeName));
    dm.closeAudioDevice();
}
TEST ("devices (0193, layer 6): an output and an input on different devices open joined in a private aggregate device, gone again once closed; latencies as JUCE's")
{
    auto mine = owndevices::makeType();
    mine->scanForDevices();
    const auto outs = mine->getDeviceNames (false), ins = mine->getDeviceNames (true);
    String o, i;
    for (auto& x : outs) for (auto& y : ins) if (o.isEmpty() && x != y) { o = x; i = y; }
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
                char text[512] = {};
                if (CFStringGetCString (name, text, sizeof (text), kCFStringEncodingUTF8) && String (text).startsWith (kf::coreaudio::privatePrefix)) ++n;
                CFRelease (name);
            }
        }
        return n;
    };
    const int before = privateOnes();
    auto m = mine->createDevice (o, i);
    CHECK (m != nullptr);
    if (m == nullptr) return;
    const auto error = m->open (channels (1), channels (3), 0, 256);
    CHECK (error.isEmpty());
    if (error.isNotEmpty()) { std::printf ("  %s\n", error.toRawUTF8()); return; }
    std::printf ("  %s with %s joined: %d in, %d out active, at %.0f Hz, %d samples, latency %d in, %d out\n", o.toRawUTF8(), i.toRawUTF8(),
                 m->getActiveInputChannels().countNumberOfSetBits(), m->getActiveOutputChannels().countNumberOfSetBits(),
                 m->getCurrentSampleRate(), m->getCurrentBufferSizeSamples(), m->getInputLatencyInSamples(), m->getOutputLatencyInSamples());
    CHECK_EQ (privateOnes(), before + 1);
    CHECK_EQ (m->getActiveInputChannels().countNumberOfSetBits(), 1);
    CHECK_EQ (m->getActiveOutputChannels().countNumberOfSetBits(), std::min (2, (int) m->getOutputChannelNames().size()));
    CHECK_EQ (m->getCurrentBufferSizeSamples(), 256);
    // Playing it uses the microphone, which macOS asks the musician to allow: only when asked for.
    if (String (std::getenv ("KALIBRE_TEST_INPUTS") != nullptr ? std::getenv ("KALIBRE_TEST_INPUTS") : "") == "on")
    {
        struct InCounter final : public kf::audio::DeviceCallback
        {
            std::atomic<int> blocks { 0 }, ins { -1 }, outs { -1 };
            void audioDeviceIOCallback (const float* const*, int numIns, float* const* o, int numOuts, int n) override
            {
                for (int c = 0; c < numOuts; ++c) std::fill_n (o[c], n, 0.0f);
                ins = numIns;
                outs = numOuts;
                blocks.fetch_add (1);
            }
            void audioDeviceAboutToStart (kf::audio::Device*) override {}
            void audioDeviceStopped() override {}
        } counter;
        m->start (&counter);
        kf::Thread::sleep (500);
        m->stop();
        std::printf ("  played joined: %d blocks, %d in, %d out\n", counter.blocks.load(), counter.ins.load(), counter.outs.load());
        CHECK (counter.blocks.load() > 0);
        CHECK_EQ (counter.ins.load(), 1);
    }
    const int ownIn = m->getInputLatencyInSamples(), ownOut = m->getOutputLatencyInSamples();
    const double rate = m->getCurrentSampleRate();
    m->close();
    m.reset();
    for (int k = 0; k < 100 && privateOnes() != before; ++k) kf::Thread::sleep (10);   // the Mac takes it away a moment later
    CHECK_EQ (privateOnes(), before);   // taken away again
   #if KALIBRE_TESTS_ASK_JUCE
    std::unique_ptr<juce::AudioIODeviceType> theirs (juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
    theirs->scanForDevices();
    std::unique_ptr<juce::AudioIODevice> t (theirs->createDevice (toJ (o), toJ (i)));
    if (t != nullptr && t->open (1, 3, rate, 256).isEmpty())
    {
        std::printf ("  JUCE's latency %d in, %d out\n", t->getInputLatencyInSamples(), t->getOutputLatencyInSamples());
        CHECK_EQ (t->getInputLatencyInSamples(), ownIn);
        CHECK_EQ (t->getOutputLatencyInSamples(), ownOut);
        t->close();
    }
   #else
    CHECK (ownIn >= 256 && ownOut >= 256);   // each at least its buffer (JUCE's sum)
   #endif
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

struct ListWatcher final : public kf::audio::DeviceType::Listener
{
    std::atomic<int> changes { 0 };
    void audioDeviceListChanged() override { changes.fetch_add (1); }
};

struct Played final : public kf::audio::DeviceCallback
{
    std::atomic<int> blocks { 0 }, errors { 0 }, starts { 0 }, stops { 0 };
    void audioDeviceIOCallback (const float* const*, int, float* const* o, int numOuts, int n) override
    {
        for (int c = 0; c < numOuts; ++c) std::fill_n (o[c], n, 0.0f);
        blocks.fetch_add (1);
    }
    void audioDeviceAboutToStart (kf::audio::Device*) override { starts.fetch_add (1); }
    void audioDeviceStopped() override { stops.fetch_add (1); }
    void audioDeviceError (const String& e) override { std::printf ("    told: %s\n", e.toRawUTF8()); errors.fetch_add (1); }
};

bool turnUntil (std::function<bool()> done, int ms = 3000)
{
    for (int t = 0; t < ms && ! done(); t += 10) kf::messages::runDispatchLoopUntil (10);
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
    CHECK (turnUntil ([&] { return has (mine->getDeviceNames (false), TestDevice::name); }));
    std::printf ("  plugged in: listed after %d change(s)\n", watcher.changes.load());
    CHECK (watcher.changes.load() > 0);
    auto d = mine->createDevice (TestDevice::name, {});
    CHECK (d != nullptr);
    if (d == nullptr) { mine->removeListener (&watcher); return; }
    CHECK (d->open ({}, channels (3), 0, 256).isEmpty());
    Played played;
    d->start (&played);
    kf::Thread::sleep (300);
    const int before = played.blocks.load();
    CHECK (before > 0);
    device.unplug();
    CHECK (turnUntil ([&] { return played.errors.load() > 0; }));
    CHECK (! d->isPlaying());
    const int after = played.blocks.load();
    kf::Thread::sleep (200);
    CHECK_EQ (played.blocks.load(), after);   // quiet
    CHECK (turnUntil ([&] { return ! has (mine->getDeviceNames (false), TestDevice::name); }));
    std::printf ("  unplugged: %d blocks before, told once, taken off the list\n", before);
    d->close();
    mine->removeListener (&watcher);
}

TEST ("devices (0193, layer 6): the device manager playing through Kalibre's own moves to another device when its own is unplugged, as with JUCE's")
{
    if (kf::coreaudio::defaultOutput() == 0) { std::printf ("  no output device on this machine\n"); return; }
    TestDevice device;
    kf::audio::DeviceManager dm;   // Kalibre's own (JUCE's ported: an API move)
    dm.addAudioDeviceType (owndevices::makeType());
    dm.setCurrentAudioDeviceType (owndevices::typeName, true);
    dm.getCurrentDeviceTypeObject()->scanForDevices();
    CHECK (turnUntil ([&] { return has (dm.getCurrentDeviceTypeObject()->getDeviceNames (false), TestDevice::name); }));
    dm.initialise (0, 2, nullptr, false);
    auto setup = dm.getAudioDeviceSetup();
    setup.outputDeviceName = TestDevice::name;
    CHECK (dm.setAudioDeviceSetup (setup, true).isEmpty());
    CHECK (dm.getCurrentAudioDevice() != nullptr && dm.getCurrentAudioDevice()->getName() == TestDevice::name);
    Played played;
    dm.addAudioCallback (&played);
    kf::Thread::sleep (200);
    device.unplug();
    CHECK (turnUntil ([&] { auto* d = dm.getCurrentAudioDevice(); return d != nullptr && d->getName() != TestDevice::name; }));
    const int moved = played.blocks.load();
    kf::Thread::sleep (300);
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
    if (names.empty()) { std::printf ("  no output device on this machine\n"); return; }
    auto d = mine->createDevice (names[(size_t) std::max (0, mine->getDefaultDeviceIndex (false))], {});
    CHECK (d != nullptr);
    if (d == nullptr) return;
    CHECK (d->open ({}, channels (3), 0, 256).isEmpty());
    Played played;
    d->start (&played);
    kf::Thread::sleep (200);
    // The musician's own rate isn't changed here: the device is told it was (the Mac's
    // own notice), and starts again at whatever it runs at.
    owndevices::simulateRateChange (*d);
    CHECK (turnUntil ([&] { return played.starts.load() == 2; }));
    const int restarted = played.blocks.load();
    kf::Thread::sleep (300);
    std::printf ("  started %d times, stopped %d, %d blocks after\n", played.starts.load(), played.stops.load(), played.blocks.load() - restarted);
    CHECK_EQ (played.stops.load(), 1);
    CHECK (played.blocks.load() > restarted);
    CHECK (d->isPlaying());
    d->close();
}
//==============================================================================
#endif
