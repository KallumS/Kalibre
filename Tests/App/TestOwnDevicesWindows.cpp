// Kalibre's own audio devices on Windows (decision 0193, layer 6 of stage 2):
// WASAPI through kf::wasapi, its three ways (shared, exclusive, low latency),
// beside JUCE's. CI's Windows machine has VB-CABLE installed for them (a
// virtual cable: what's played into "CABLE Input" comes back on "CABLE
// Output"); on a machine with no sound device they say so and stop.
#include "Check.h"
#include "Threads.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnAudioDevice.h"
#include "OwnDeviceAsJuce.h"

#if KF_WINDOWS
#include <atomic>
#include <cmath>
#include <mutex>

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

struct Kind
{
    WASAPIDeviceMode juce;
    const char* own;
};
const Kind kinds[] { { WASAPIDeviceMode::shared, owndevices::wasapiTypeName },
                     { WASAPIDeviceMode::exclusive, owndevices::wasapiExclusiveTypeName },
                     { WASAPIDeviceMode::sharedLowLatency, owndevices::wasapiLowLatencyTypeName } };

std::unique_ptr<AudioIODeviceType> ownKind (const char* name)
{
    for (auto& t : testing::asJuce (owndevices::makeTypes()))
        if (t->getTypeName() == name) return std::move (t);
    return nullptr;
}

struct Counter final : public AudioIODeviceCallback
{
    std::atomic<int> blocks { 0 }, wrongSize { 0 }, starts { 0 }, stops { 0 }, ins { -1 }, outs { -1 };
    std::atomic<bool> tone { false };
    std::atomic<float> loudestIn { 0 };
    double phase = 0, rate = 48000;
    int size = 0;
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIns, float* const* o, int numOuts, int n, const AudioIODeviceCallbackContext&) override
    {
        // A 440 Hz tone at half level, if asked; the loudest the inputs heard.
        for (int k = 0; k < n; ++k)
        {
            const float v = tone.load() ? 0.5f * (float) std::sin (phase) : 0.0f;
            phase += 2.0 * MathConstants<double>::pi * 440.0 / rate;
            for (int c = 0; c < numOuts; ++c) o[c][k] = v;
        }
        float most = loudestIn.load();
        for (int c = 0; c < numIns; ++c) most = jmax (most, FloatVectorOperations::findMaximum (in[c], n), -FloatVectorOperations::findMinimum (in[c], n));
        loudestIn = most;
        if (size > 0 && n != size) wrongSize.fetch_add (1);
        ins = numIns;
        outs = numOuts;
        blocks.fetch_add (1);
    }
    void audioDeviceAboutToStart (AudioIODevice* d) override { size = d->getCurrentBufferSizeSamples(); rate = d->getCurrentSampleRate(); starts.fetch_add (1); }
    void audioDeviceStopped() override { stops.fetch_add (1); }
};

bool anyDevice()
{
    auto t = ownKind (owndevices::wasapiTypeName);
    if (t == nullptr) return false;
    t->scanForDevices();
    if (t->getDeviceNames (false).isEmpty()) { std::printf ("  no sound device on this machine (CI installs VB-CABLE)\n"); return false; }
    return true;
}

// VB-CABLE's two ends, as its driver names them: what's played into its output
// ("Speakers (VB-Audio Virtual Cable)", or "CABLE Input …" in other versions) comes
// back on its input ("CABLE Output (VB-Audio Virtual Cable)").
bool isCableOut (const String& n) { return n.contains ("VB-Audio Virtual Cable") && ! n.contains ("16 Ch") && (n.startsWith ("Speakers") || n.startsWith ("CABLE Input")); }
bool isCableIn (const String& n) { return n.startsWith ("CABLE Output"); }

// The pair the tests play: VB-CABLE's two ends if they're there, else the defaults.
std::pair<String, String> pairOf (AudioIODeviceType& t)
{
    String out = t.getDeviceNames (false)[0], in = t.getDeviceNames (true)[0];
    for (auto& n : t.getDeviceNames (false)) if (isCableOut (n)) out = n;
    for (auto& n : t.getDeviceNames (true)) if (isCableIn (n)) in = n;
    return { out, in };
}
} // namespace

TEST ("devices (0193, layer 6): Kalibre's own WASAPI lists Windows' devices as JUCE's does, all three ways: names, channels, rates, buffer sizes")
{
    if (! anyDevice()) return;
    for (auto& k : kinds)
    {
        std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_WASAPI (k.juce));
        auto mine = ownKind (k.own);
        CHECK (theirs != nullptr && mine != nullptr);
        if (theirs == nullptr || mine == nullptr) continue;
        theirs->scanForDevices();
        mine->scanForDevices();
        std::printf ("  %s\n", k.own);
        for (bool inputs : { false, true })
        {
            const auto t = theirs->getDeviceNames (inputs), m = mine->getDeviceNames (inputs);
            std::printf ("    %s: [%s]%s\n", inputs ? "inputs" : "outputs", join (m).toRawUTF8(), t == m ? "" : ("  JUCE's: [" + join (t) + "]").toRawUTF8());
            CHECK (t == m);
            for (auto& name : t)
            {
                std::unique_ptr<AudioIODevice> a (theirs->createDevice (inputs ? String() : name, inputs ? name : String()));
                std::unique_ptr<AudioIODevice> b (mine->createDevice (inputs ? String() : name, inputs ? name : String()));
                CHECK ((a == nullptr) == (b == nullptr));   // a device one can't open, the other can't either
                if (a == nullptr || b == nullptr) continue;
                const bool same = a->getOutputChannelNames() == b->getOutputChannelNames() && a->getInputChannelNames() == b->getInputChannelNames()
                                  && a->getAvailableSampleRates() == b->getAvailableSampleRates() && a->getAvailableBufferSizes() == b->getAvailableBufferSizes()
                                  && a->getDefaultBufferSize() == b->getDefaultBufferSize();
                std::printf ("      %s: %d out, %d in, rates %s, sizes %s, default %d%s\n", name.toRawUTF8(), b->getOutputChannelNames().size(),
                             b->getInputChannelNames().size(), join (b->getAvailableSampleRates()).toRawUTF8(), join (b->getAvailableBufferSizes()).toRawUTF8(),
                             b->getDefaultBufferSize(), same ? "" : "  DIFFERENT");
                if (! same)
                    std::printf ("        JUCE's: %d out, %d in, rates %s, sizes %s, default %d\n", a->getOutputChannelNames().size(), a->getInputChannelNames().size(),
                                 join (a->getAvailableSampleRates()).toRawUTF8(), join (a->getAvailableBufferSizes()).toRawUTF8(), a->getDefaultBufferSize());
                CHECK (same);
            }
        }
        CHECK_EQ (testing::toJ (owndevices::ownTypeFor (theirs->getTypeName())), String (k.own));
    }
}

TEST ("devices (0193, layer 6): Kalibre's own WASAPI plays an output and an input together, all three ways: on time, the same latency and channels as JUCE's")
{
    if (! anyDevice()) return;
    for (auto& k : kinds)
    {
        std::unique_ptr<AudioIODeviceType> theirs (AudioIODeviceType::createAudioIODeviceType_WASAPI (k.juce));
        auto mine = ownKind (k.own);
        if (theirs == nullptr || mine == nullptr) { CHECK (false); continue; }
        theirs->scanForDevices();
        mine->scanForDevices();
        const auto [out, in] = pairOf (*mine);
        std::printf ("  %s: %s with %s\n", k.own, out.toRawUTF8(), in.toRawUTF8());
        String errors[2];
        int latencyIn[2] {}, latencyOut[2] {}, sizes[2] {};
        double rates[2] {};
        BigInteger activeIn[2], activeOut[2];
        int which = 0;
        for (auto* type : { mine.get(), theirs.get() })
        {
            const int w = which++;
            std::unique_ptr<AudioIODevice> d (type->createDevice (out, in));
            if (d == nullptr) { errors[w] = "not made"; continue; }
            BigInteger two;
            two.setRange (0, 2, true);
            errors[w] = d->open (two, two, 0, 0);
            std::printf ("    %s: %s\n", w == 0 ? "Kalibre's" : "JUCE's", errors[w].isEmpty() ? "open" : errors[w].toRawUTF8());
            if (errors[w].isNotEmpty()) continue;
            Counter counter;
            d->start (&counter);
            kf::Thread::sleep (1000);
            d->stop();
            latencyIn[w] = d->getInputLatencyInSamples(); latencyOut[w] = d->getOutputLatencyInSamples();
            sizes[w] = d->getCurrentBufferSizeSamples(); rates[w] = d->getCurrentSampleRate();
            activeIn[w] = d->getActiveInputChannels(); activeOut[w] = d->getActiveOutputChannels();
            const double expected = rates[w] / jmax (1, sizes[w]);
            std::printf ("      %.0f Hz, %d samples: %d blocks in a second (about %.0f), %d of another size, %d in and %d out given, latency %d in, %d out\n",
                         rates[w], sizes[w], counter.blocks.load(), expected, counter.wrongSize.load(), counter.ins.load(), counter.outs.load(),
                         latencyIn[w], latencyOut[w]);
            CHECK (counter.blocks.load() > expected * 0.6 && counter.blocks.load() < expected * 1.4);
            CHECK_EQ (counter.wrongSize.load(), 0);
            CHECK_EQ (counter.starts.load(), 1);
            CHECK_EQ (counter.stops.load(), 1);
            CHECK_EQ (counter.outs.load(), jmin (2, d->getOutputChannelNames().size()));
            CHECK_EQ (counter.ins.load(), jmin (2, d->getInputChannelNames().size()));
            d->close();
        }
        // Where JUCE's can't open this way (exclusive or low latency may not be offered), neither does Kalibre's.
        CHECK_EQ (errors[0].isEmpty(), errors[1].isEmpty());
        if (errors[0].isNotEmpty() || errors[1].isNotEmpty()) continue;
        CHECK_EQ (rates[0], rates[1]);
        CHECK_EQ (sizes[0], sizes[1]);
        CHECK_EQ (latencyIn[0], latencyIn[1]);
        CHECK_EQ (latencyOut[0], latencyOut[1]);
        CHECK (activeIn[0] == activeIn[1]);
        CHECK (activeOut[0] == activeOut[1]);
    }
}

TEST ("devices (0193, layer 6): what Kalibre's own WASAPI plays into VB-CABLE comes back on its other end, heard")
{
    if (! anyDevice()) return;
    auto mine = ownKind (owndevices::wasapiTypeName);
    mine->scanForDevices();
    const auto [out, in] = pairOf (*mine);
    if (! isCableOut (out) || ! isCableIn (in)) { std::printf ("  VB-CABLE isn't here\n"); return; }
    std::unique_ptr<AudioIODevice> d (mine->createDevice (out, in));
    CHECK (d != nullptr);
    if (d == nullptr) return;
    BigInteger two;
    two.setRange (0, 2, true);
    CHECK (d->open (two, two, 0, 0).isEmpty());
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
    AudioDeviceManager dm;
    for (auto& t : testing::asJuce (owndevices::makeTypes())) dm.addAudioDeviceType (std::move (t));
    dm.initialise (0, 2, nullptr, true);
    dm.setCurrentAudioDeviceType (testing::toJ (owndevices::ownTypeFor ("Windows Audio")), true);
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
