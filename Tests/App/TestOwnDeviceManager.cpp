// Stage 6 (0199), layer 7, piece 5b: Kalibre's own device manager held to JUCE's
// AudioDeviceManager while JUCE is still there. The same made-up sound cards on
// both sides (one description, two shapes), the same steps, and after each one
// every answer listed: the kind and device chosen, the setup, Audio.xml, every
// call the devices were given and every call the callbacks heard, with the
// sound they made. Every line must be the same.
//
// Since piece 8 of layer 7 (20 December) JUCE's side runs only while JUCE is here
// (KALIBRE_TESTS_ASK_JUCE): what it answered is kept in Tests/App/References/devices/
// (a file per system where it rests on the system), and Kalibre's is held to that.

#include "Check.h"
#include "References.h"
#include "Messages.h"
#include "DeviceManager.h"
#include "Engine.h"
#include "Folders.h"
#include "PluginManager.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_audio_devices/juce_audio_devices.h>
 #include <juce_audio_utils/juce_audio_utils.h>
#endif
#include "AudioSetup.h"
#include "OwnMidi.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace
{
namespace refs = kal::testing::references;

#if KALIBRE_TESTS_ASK_JUCE
std::string text (const juce::String& s) { return s.toStdString(); }
#endif
std::string text (const kf::String& s) { return s.toStdString(); }

std::string num (double v)
{
    char b[64];
    std::snprintf (b, sizeof (b), "%.17g", v);
    return b;
}

// One made-up card.
struct Card
{
    std::string name;
    int ins = 0, outs = 0;
    std::vector<double> rates;
    std::vector<int> sizes, sizesHigh;   // sizesHigh: what it offers once open at 88.2 kHz or more
    int defaultSize = 512;
    double rate = 48000;                 // what it runs at before it's opened
    bool failOpen = false;
};

struct Kind
{
    std::string name;
    std::vector<Card> cards;
    std::vector<std::string> outNames, inNames;
    int defaultOut = 0, defaultIn = 0;
    bool separate = true;
};

using Bits = std::vector<bool>;

std::string bitsText (const Bits& b)
{
    std::string s;
    for (size_t i = b.size(); i-- > 0;) s += b[i] ? '1' : '0';
    while (s.size() > 1 && s[0] == '0') s.erase (0, 1);
    return s.empty() ? "0" : s;
}

const Card* findCard (const Kind& k, const std::string& n)
{
    for (auto& c : k.cards) if (c.name == n) return &c;
    return nullptr;
}

// What both shapes of a device do, logged.
struct Core
{
    std::vector<std::string>& log;
    Card out, in;                        // either may be empty-named
    bool joined;
    std::string name;
    bool opened = false, playing = false;
    double rate = 0;
    int size = 0;
    Bits activeIns, activeOuts;
    std::string lastError;

    Core (std::vector<std::string>& l, const Card* o, const Card* i)
        : log (l), out (o ? *o : Card()), in (i ? *i : Card()), joined (o && i && o->name != i->name)
    {
        name = o ? o->name : i->name;
        rate = o ? o->rate : i->rate;
        log.push_back ("made " + (o ? o->name : std::string ("-")) + "/" + (i ? i->name : std::string ("-")));
    }
    const Card& clock() const { return out.name.empty() ? in : out; }
    std::vector<double> rates() const
    {
        if (out.name.empty()) return in.rates;
        if (in.name.empty() || ! joined) return out.rates;
        std::vector<double> r;
        for (auto x : out.rates) if (std::find (in.rates.begin(), in.rates.end(), x) != in.rates.end()) r.push_back (x);
        return r;
    }
    std::vector<int> sizes() const
    {
        const auto& c = clock();
        return opened && rate >= 88200 && ! c.sizesHigh.empty() ? c.sizesHigh : c.sizes;
    }
    std::vector<std::string> outNames() const { std::vector<std::string> v; for (int i = 0; i < out.outs; ++i) v.push_back ("Out " + std::to_string (i + 1)); return v; }
    std::vector<std::string> inNames() const { std::vector<std::string> v; for (int i = 0; i < in.ins; ++i) v.push_back ("In " + std::to_string (i + 1)); return v; }
    std::string open (const Bits& i, const Bits& o, double r, int s)
    {
        log.push_back (name + ": open ins " + bitsText (i) + " outs " + bitsText (o) + " at " + num (r) + ", " + std::to_string (s));
        if (clock().failOpen || (! out.name.empty() && out.failOpen)) { lastError = "It won't open"; return lastError; }
        lastError.clear();
        activeIns.assign ((size_t) in.ins, false);
        activeOuts.assign ((size_t) out.outs, false);
        for (size_t c = 0; c < activeIns.size() && c < i.size(); ++c) activeIns[c] = i[c];
        for (size_t c = 0; c < activeOuts.size() && c < o.size(); ++c) activeOuts[c] = o[c];
        while (! activeIns.empty() && ! activeIns.back()) activeIns.pop_back();
        while (! activeOuts.empty() && ! activeOuts.back()) activeOuts.pop_back();
        opened = true;
        rate = r;
        size = s;
        return {};
    }
    int count (const Bits& b) const { return (int) std::count (b.begin(), b.end(), true); }
};

//==============================================================================
// JUCE's shape.
#if KALIBRE_TESTS_ASK_JUCE
class JDevice final : public juce::AudioIODevice
{
public:
    JDevice (Core c) : AudioIODevice (c.name, "?"), core (std::move (c)) {}
    ~JDevice() override { close(); }
    Core core;
    juce::AudioIODeviceCallback* cb = nullptr;
    void setType (const juce::String& t) { typeName = t; }

    juce::StringArray getOutputChannelNames() override { juce::StringArray a; for (auto& s : core.outNames()) a.add (s); return a; }
    juce::StringArray getInputChannelNames() override { juce::StringArray a; for (auto& s : core.inNames()) a.add (s); return a; }
    juce::Array<double> getAvailableSampleRates() override { juce::Array<double> a; for (auto r : core.rates()) a.add (r); return a; }
    juce::Array<int> getAvailableBufferSizes() override { juce::Array<int> a; for (auto s : core.sizes()) a.add (s); return a; }
    int getDefaultBufferSize() override { return core.clock().defaultSize; }
    static Bits bits (const juce::BigInteger& b) { Bits v; for (int i = 0; i <= b.getHighestBit(); ++i) v.push_back (b[i]); return v; }
    static juce::BigInteger big (const Bits& b) { juce::BigInteger x; for (size_t i = 0; i < b.size(); ++i) x.setBit ((int) i, b[i]); return x; }
    juce::String open (const juce::BigInteger& i, const juce::BigInteger& o, double r, int s) override { return core.open (bits (i), bits (o), r, s); }
    void close() override { if (core.opened) { stop(); core.log.push_back (core.name + ": close"); core.opened = false; } }
    bool isOpen() override { return core.opened; }
    void start (juce::AudioIODeviceCallback* c) override
    {
        core.log.push_back (core.name + ": start");
        if (c == nullptr || ! core.opened) return;
        c->audioDeviceAboutToStart (this);
        cb = c;
        core.playing = true;
    }
    void stop() override
    {
        if (! core.playing) return;
        core.log.push_back (core.name + ": stop");
        core.playing = false;
        auto* c = cb;
        cb = nullptr;
        if (c != nullptr) c->audioDeviceStopped();
    }
    bool isPlaying() override { return core.playing; }
    juce::String getLastError() override { return core.lastError; }
    int getCurrentBufferSizeSamples() override { return core.size; }
    double getCurrentSampleRate() override { return core.rate; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return big (core.activeOuts); }
    juce::BigInteger getActiveInputChannels() const override { return big (core.activeIns); }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
    void fail (const char* why) { if (cb != nullptr) cb->audioDeviceError (why); }
    void drive (int n, std::vector<std::vector<float>>& ins, std::vector<std::vector<float>>& outs)
    {
        std::vector<const float*> ip; std::vector<float*> op;
        for (auto& b : ins) ip.push_back (b.data());
        for (auto& b : outs) op.push_back (b.data());
        if (cb != nullptr) cb->audioDeviceIOCallbackWithContext (ip.data(), (int) ip.size(), op.data(), (int) op.size(), n, {});
    }
};

class JKind final : public juce::AudioIODeviceType
{
public:
    JKind (Kind k, std::vector<std::string>& l) : AudioIODeviceType (k.name), kind (std::move (k)), log (l) {}
    Kind kind;
    std::vector<std::string>& log;
    void scanForDevices() override { log.push_back (kind.name + ": scan"); }
    juce::StringArray getDeviceNames (bool in) const override { juce::StringArray a; for (auto& s : in ? kind.inNames : kind.outNames) a.add (s); return a; }
    int getDefaultDeviceIndex (bool in) const override { return in ? kind.defaultIn : kind.defaultOut; }
    int getIndexOfDevice (juce::AudioIODevice* d, bool in) const override { return getDeviceNames (in).indexOf (d != nullptr ? d->getName() : juce::String()); }
    bool hasSeparateInputsAndOutputs() const override { return kind.separate; }
    juce::AudioIODevice* createDevice (const juce::String& o, const juce::String& i) override
    {
        const auto* oc = o.isEmpty() ? nullptr : findCard (kind, o.toStdString());
        const auto* ic = i.isEmpty() ? nullptr : findCard (kind, i.toStdString());
        if (oc == nullptr && ic == nullptr) return nullptr;
        auto* d = new JDevice (Core (log, oc, ic));
        d->setType (kind.name);
        return d;
    }
    void changed() { callDeviceChangeListeners(); }
};
#endif

//==============================================================================
// Kalibre's shape.
class KDevice final : public kf::audio::Device
{
public:
    KDevice (Core c, const std::string& type) : Device (c.name, type), core (std::move (c)) {}
    ~KDevice() override { close(); }
    Core core;
    kf::audio::DeviceCallback* cb = nullptr;

    std::vector<kf::String> getOutputChannelNames() override { std::vector<kf::String> a; for (auto& s : core.outNames()) a.push_back (s); return a; }
    std::vector<kf::String> getInputChannelNames() override { std::vector<kf::String> a; for (auto& s : core.inNames()) a.push_back (s); return a; }
    std::vector<double> getAvailableSampleRates() override { return core.rates(); }
    std::vector<int> getAvailableBufferSizes() override { return core.sizes(); }
    int getDefaultBufferSize() override { return core.clock().defaultSize; }
    static Bits bits (const kf::audio::Channels& b) { Bits v; for (int i = 0; i <= b.getHighestBit(); ++i) v.push_back (b[i]); return v; }
    static kf::audio::Channels chans (const Bits& b) { kf::audio::Channels x; for (size_t i = 0; i < b.size(); ++i) x.setBit ((int) i, b[i]); return x; }
    kf::String open (const kf::audio::Channels& i, const kf::audio::Channels& o, double r, int s) override { return core.open (bits (i), bits (o), r, s); }
    void close() override { if (core.opened) { stop(); core.log.push_back (core.name + ": close"); core.opened = false; } }
    bool isOpen() override { return core.opened; }
    void start (kf::audio::DeviceCallback* c) override
    {
        core.log.push_back (core.name + ": start");
        if (c == nullptr || ! core.opened) return;
        c->audioDeviceAboutToStart (this);
        cb = c;
        core.playing = true;
    }
    void stop() override
    {
        if (! core.playing) return;
        core.log.push_back (core.name + ": stop");
        core.playing = false;
        auto* c = cb;
        cb = nullptr;
        if (c != nullptr) c->audioDeviceStopped();
    }
    bool isPlaying() override { return core.playing; }
    kf::String getLastError() override { return core.lastError; }
    int getCurrentBufferSizeSamples() override { return core.size; }
    double getCurrentSampleRate() override { return core.rate; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { return chans (core.activeOuts); }
    kf::audio::Channels getActiveInputChannels() const override { return chans (core.activeIns); }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
    void fail (const char* why) { if (cb != nullptr) cb->audioDeviceError (why); }
    void drive (int n, std::vector<std::vector<float>>& ins, std::vector<std::vector<float>>& outs)
    {
        std::vector<const float*> ip; std::vector<float*> op;
        for (auto& b : ins) ip.push_back (b.data());
        for (auto& b : outs) op.push_back (b.data());
        if (cb != nullptr) cb->audioDeviceIOCallback (ip.data(), (int) ip.size(), op.data(), (int) op.size(), n);
    }
};

class KKind final : public kf::audio::DeviceType
{
public:
    KKind (Kind k, std::vector<std::string>& l) : DeviceType (k.name), kind (std::move (k)), log (l) {}
    Kind kind;
    std::vector<std::string>& log;
    void scanForDevices() override { log.push_back (kind.name + ": scan"); }
    std::vector<kf::String> getDeviceNames (bool in) const override { std::vector<kf::String> a; for (auto& s : in ? kind.inNames : kind.outNames) a.push_back (s); return a; }
    int getDefaultDeviceIndex (bool in) const override { return in ? kind.defaultIn : kind.defaultOut; }
    int getIndexOfDevice (kf::audio::Device* d, bool in) const override
    {
        const auto& names = in ? kind.inNames : kind.outNames;
        const auto it = d != nullptr ? std::find (names.begin(), names.end(), d->getName().toStdString()) : names.end();
        return it == names.end() ? -1 : (int) (it - names.begin());
    }
    bool hasSeparateInputsAndOutputs() const override { return kind.separate; }
    std::unique_ptr<kf::audio::Device> createDevice (const kf::String& o, const kf::String& i) override
    {
        const auto* oc = o.isEmpty() ? nullptr : findCard (kind, o.toStdString());
        const auto* ic = i.isEmpty() ? nullptr : findCard (kind, i.toStdString());
        if (oc == nullptr && ic == nullptr) return nullptr;
        return std::make_unique<KDevice> (Core (log, oc, ic), kind.name);
    }
    void changed() { callDeviceChangeListeners(); }
};

//==============================================================================
// A callback that says what it heard and writes a sound of its own over the outputs.
struct Heard
{
    std::vector<std::string>& log;
    int id;
    void started (double rate, int size, int ins, int outs) { log.push_back ("callback " + std::to_string (id) + ": about to start at " + num (rate) + ", " + std::to_string (size) + ", " + std::to_string (ins) + " in, " + std::to_string (outs) + " out"); }
    void block (const float* const* ins, int numIns, float* const* outs, int numOuts, int n)
    {
        log.push_back ("callback " + std::to_string (id) + ": " + std::to_string (n) + " samples, " + std::to_string (numIns) + " in, " + std::to_string (numOuts) + " out");
        for (int c = 0; c < numOuts; ++c)
            for (int j = 0; j < n; ++j)
                outs[c][j] = (float) (id * 1000 + c * 10 + j % 7) + (numIns > 0 ? ins[0][j] : 0.0f);
    }
};

#if KALIBRE_TESTS_ASK_JUCE
struct JHeard final : juce::AudioIODeviceCallback, Heard
{
    JHeard (std::vector<std::string>& l, int i) : Heard { l, i } {}
    void audioDeviceIOCallbackWithContext (const float* const* i, int ni, float* const* o, int no, int n, const juce::AudioIODeviceCallbackContext&) override { block (i, ni, o, no, n); }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { started (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples(), d->getActiveInputChannels().countNumberOfSetBits(), d->getActiveOutputChannels().countNumberOfSetBits()); }
    void audioDeviceStopped() override { log.push_back ("callback " + std::to_string (id) + ": stopped"); }
    void audioDeviceError (const juce::String& e) override { log.push_back ("callback " + std::to_string (id) + ": error " + e.toStdString()); }
};
#endif

struct KHeard final : kf::audio::DeviceCallback, Heard
{
    KHeard (std::vector<std::string>& l, int i) : Heard { l, i } {}
    void audioDeviceIOCallback (const float* const* i, int ni, float* const* o, int no, int n) override { block (i, ni, o, no, n); }
    void audioDeviceAboutToStart (kf::audio::Device* d) override { started (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples(), d->getActiveInputChannels().countNumberOfSetBits(), d->getActiveOutputChannels().countNumberOfSetBits()); }
    void audioDeviceStopped() override { log.push_back ("callback " + std::to_string (id) + ": stopped"); }
    void audioDeviceError (const kf::String& e) override { log.push_back ("callback " + std::to_string (id) + ": error " + e.toStdString()); }
};

//==============================================================================
std::vector<Kind> world()
{
    Kind one;
    one.name = "One";
    one.cards = {
        { "Speakers", 0, 2, { 44100, 48000 }, { 64, 128, 256, 512, 1024 }, {}, 512, 48000 },
        { "Interface", 4, 6, { 44100, 48000, 88200, 96000 }, { 32, 64, 128, 256, 512, 1024, 2048 }, { 64, 128, 256, 512, 1024, 2048 }, 256, 44100 },
        { "Mic", 1, 0, { 16000, 44100 }, { 128, 256, 512 }, {}, 512, 44100 },
        { "Headset", 1, 2, { 8000, 16000 }, { 160, 320 }, {}, 320, 16000 },
    };
    one.outNames = { "Speakers", "Interface", "Headset" };
    one.inNames = { "Interface", "Mic", "Headset" };
    one.defaultOut = 0;
    one.defaultIn = 2;   // the headset's: no rate shared with the speakers, so another is looked for

    Kind two;
    two.name = "Two";
    two.separate = false;
    Card broken { "Broken", 2, 2, { 44100 }, { 256 }, {}, 256, 44100 };
    broken.failOpen = true;
    two.cards = { { "Loop", 2, 2, { 44100 }, { 256 }, {}, 256, 44100 }, broken };
    two.outNames = { "Loop", "Broken" };
    two.inNames = { "Loop", "Broken" };
    return { one, two };
}

template <typename Setup>
std::string describeSetup (const Setup& s)
{
    std::string r;
    r += "out '" + text (s.outputDeviceName) + "' in '" + text (s.inputDeviceName) + "' at " + num (s.sampleRate) + ", " + std::to_string (s.bufferSize);
   #if KALIBRE_TESTS_ASK_JUCE
    if constexpr (std::is_same_v<Setup, juce::AudioDeviceManager::AudioDeviceSetup>)
        r += ", ins " + text (s.inputChannels.toString (2)) + " outs " + text (s.outputChannels.toString (2));
    else
   #endif
        r += ", ins " + text (s.inputChannels.toString2()) + " outs " + text (s.outputChannels.toString2());
    r += std::string (", default ins ") + (s.useDefaultInputChannels ? "yes" : "no") + ", default outs " + (s.useDefaultOutputChannels ? "yes" : "no");
    return r;
}

// One side: its manager, its kinds and its callbacks.
template <typename Manager, typename KindT, typename DeviceT, typename HeardT>
struct Side
{
    std::vector<std::string> log;
    std::unique_ptr<Manager> dm = std::make_unique<Manager>();
    std::vector<KindT*> kinds;
    HeardT one { log, 1 }, two { log, 2 };

    Side()
    {
        for (auto& k : world())
        {
            auto t = std::make_unique<KindT> (k, log);
            kinds.push_back (t.get());
            dm->addAudioDeviceType (std::move (t));
        }
    }
    ~Side()
    {
        dm->removeAudioCallback (&one);
        dm->removeAudioCallback (&two);
        dm.reset();
    }

    DeviceT* device() const { return dynamic_cast<DeviceT*> (dm->getCurrentAudioDevice()); }

    std::string describe (const std::string& step, const std::string& error)
    {
        std::string r = "== " + step + "\n";
        for (auto& l : log) r += l + "\n";
        log.clear();
        r += "error: '" + error + "'\n";
        r += "kind: " + text (dm->getCurrentAudioDeviceType()) + "\n";
        auto* d = dm->getCurrentAudioDevice();
        r += "device: " + (d != nullptr ? text (d->getName()) + " (" + text (d->getTypeName()) + ")" + (d->isOpen() ? " open" : " shut") + (d->isPlaying() ? " playing" : "") : std::string ("none")) + "\n";
        r += "setup: " + describeSetup (dm->getAudioDeviceSetup()) + "\n";
        auto x = dm->createStateXml();
        r += "state: " + (x != nullptr ? text (x->toString()) : std::string ("none")) + "\n";
        std::string kindsNow;
        for (auto& t : dm->getAvailableDeviceTypes()) kindsNow += text (t->getTypeName()) + " ";
        r += "kinds: " + kindsNow + "\n";
        return r;
    }

    // A block from the device: its inputs a known sound, then what came out.
    std::string drive (int n)
    {
        auto* d = device();
        if (d == nullptr) return "no device\n";
        std::vector<std::vector<float>> ins ((size_t) d->core.count (d->core.activeIns), std::vector<float> ((size_t) n));
        std::vector<std::vector<float>> outs ((size_t) d->core.count (d->core.activeOuts), std::vector<float> ((size_t) n, -1.0f));
        for (size_t c = 0; c < ins.size(); ++c)
            for (int j = 0; j < n; ++j) ins[c][(size_t) j] = (float) c + 0.5f + (float) (j % 3);
        d->drive (n, ins, outs);
        std::string r;
        for (auto& l : log) r += l + "\n";
        log.clear();
        for (size_t c = 0; c < outs.size(); ++c)
        {
            double sum = 0;
            for (auto v : outs[c]) sum += v;
            r += "out " + std::to_string (c) + ": sum " + num (sum) + ", first " + num (outs[c][0]) + ", last " + num (outs[c].back()) + "\n";
        }
        return r;
    }
};

#if KALIBRE_TESTS_ASK_JUCE
using JSide = Side<juce::AudioDeviceManager, JKind, JDevice, JHeard>;
#endif
using KSide = Side<kf::audio::DeviceManager, KKind, KDevice, KHeard>;

// Each step's answer a line at a time.
std::vector<std::string> linesOf (const std::vector<std::string>& steps)
{
    std::vector<std::string> out;
    for (auto& step : steps)
        for (auto& l : kf::fromLines (kf::String (step))) out.push_back (l.toStdString());
    return out;
}

template <typename SideT, typename SetupT, typename XmlT>
void steps (SideT& s, std::vector<std::string>& out, bool withTypeChange)
{
    auto step = [&] (const std::string& name, auto&& f) { const auto e = f(); out.push_back (s.describe (name, text (e))); };

    step ("defaults, two ins and two outs", [&] { return s.dm->initialise (2, 2, nullptr, true); });
    step ("two callbacks", [&] { s.dm->addAudioCallback (&s.one); s.dm->addAudioCallback (&s.two); return decltype (s.dm->initialise (0, 0, nullptr, false)) {}; });
    out.push_back ("a block\n" + s.drive (s.dm->getCurrentAudioDevice() ? s.dm->getCurrentAudioDevice()->getCurrentBufferSizeSamples() : 0));
    out.push_back ("a block twice as long as the device said, and a bit\n" + s.drive (2 * (s.dm->getCurrentAudioDevice() ? s.dm->getCurrentAudioDevice()->getCurrentBufferSizeSamples() : 0) + 5));
    {
        // The Test button's tone, through to its end, with the meters watched.
        auto inLevel = s.dm->getInputLevelGetter();
        auto outLevel = s.dm->getOutputLevelGetter();
        s.dm->playTestSound();
        const int size = s.dm->getCurrentAudioDevice() ? s.dm->getCurrentAudioDevice()->getCurrentBufferSizeSamples() : 0;
        for (int b = 0; b < 5; ++b)
            out.push_back ("the test tone, block " + std::to_string (b) + "\n" + s.drive (size * 30)
                           + "levels: in " + num (inLevel->getCurrentLevel()) + ", out " + num (outLevel->getCurrentLevel()) + "\n");
    }

    step ("the interface at 90 kHz and 40 samples", [&]
    {
        auto setup = s.dm->getAudioDeviceSetup();
        setup.outputDeviceName = setup.inputDeviceName = "Interface";
        setup.sampleRate = 90000;
        setup.bufferSize = 40;
        return s.dm->setAudioDeviceSetup (setup, true);
    });
    out.push_back ("a block\n" + s.drive (64));
    step ("ins 1 and 3 only, outs as they are", [&]
    {
        auto setup = s.dm->getAudioDeviceSetup();
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        setup.inputChannels.setBit (1);
        setup.inputChannels.setBit (3);
        return s.dm->setAudioDeviceSetup (setup, true);
    });
    out.push_back ("a block\n" + s.drive (64));
    step ("the same again", [&] { auto setup = s.dm->getAudioDeviceSetup(); return s.dm->setAudioDeviceSetup (setup, true); });
    step ("a device not there", [&] { auto setup = s.dm->getAudioDeviceSetup(); setup.outputDeviceName = "Nowhere"; return s.dm->setAudioDeviceSetup (setup, true); });
    step ("the speakers, at no rate or size", [&]
    {
        auto setup = s.dm->getAudioDeviceSetup();
        setup.outputDeviceName = "Speakers";
        setup.inputDeviceName = "Mic";
        setup.sampleRate = 0;
        setup.bufferSize = 0;
        return s.dm->setAudioDeviceSetup (setup, true);
    });
    step ("closed", [&] { s.dm->closeAudioDevice(); return decltype (s.dm->initialise (0, 0, nullptr, false)) {}; });
    step ("started again", [&] { s.dm->restartLastAudioDevice(); return decltype (s.dm->initialise (0, 0, nullptr, false)) {}; });
    step ("an error from the device", [&] { if (auto* d = s.device()) d->fail ("unplugged"); return decltype (s.dm->initialise (0, 0, nullptr, false)) {}; });
    step ("nothing chosen", [&] { auto setup = s.dm->getAudioDeviceSetup(); setup.outputDeviceName = {}; setup.inputDeviceName = {}; return s.dm->setAudioDeviceSetup (setup, true); });

    XmlT saved ("DEVICESETUP");
    saved.setAttribute ("deviceType", "Gone");
    saved.setAttribute ("audioOutputDeviceName", "Loop");
    saved.setAttribute ("audioInputDeviceName", "Loop");
    saved.setAttribute ("audioDeviceRate", 44000.0);
    saved.setAttribute ("audioDeviceBufferSize", 100);
    saved.setAttribute ("audioDeviceOutChans", "1");
    step ("Audio.xml naming a kind no longer there", [&] { return s.dm->initialise (2, 2, &saved, true); });
    out.push_back ("a block\n" + s.drive (256));

    XmlT broken ("DEVICESETUP");
    broken.setAttribute ("deviceType", "Two");
    broken.setAttribute ("audioDeviceName", "Broken");
    step ("Audio.xml naming one that won't open, the default on failure", [&] { return s.dm->initialise (2, 2, &broken, true); });
    step ("again, no default on failure", [&] { return s.dm->initialise (2, 2, &broken, false); });

    XmlT odd ("DEVICESETUP");
    odd.setAttribute ("deviceType", "One");
    odd.setAttribute ("audioOutputDeviceName", "Interface");
    odd.setAttribute ("audioInputDeviceName", " interface ");
    odd.setAttribute ("audioDeviceInChans", "1x0 1");
    odd.setAttribute ("audioDeviceOutChans", "000");
    step ("Audio.xml with odd channels and a name in other case", [&] { return s.dm->initialise (2, 2, &odd, true); });
    step ("another rate on the interface", [&] { auto setup = s.dm->getAudioDeviceSetup(); setup.sampleRate = 96000; return s.dm->setAudioDeviceSetup (setup, false); });

    if (withTypeChange)
    {
        step ("the other kind", [&] { s.dm->setCurrentAudioDeviceType ("Two", true); return decltype (s.dm->initialise (0, 0, nullptr, false)) {}; });
        step ("back to the first kind, as it was", [&] { s.dm->setCurrentAudioDeviceType ("One", true); return decltype (s.dm->initialise (0, 0, nullptr, false)) {}; });
    }

    step ("the interface unplugged", [&]
    {
        auto* k = s.kinds[0];
        for (auto* names : { &k->kind.outNames, &k->kind.inNames })
            names->erase (std::remove (names->begin(), names->end(), std::string ("Interface")), names->end());
        k->kind.defaultIn = 1;
        k->changed();
        return decltype (s.dm->initialise (0, 0, nullptr, false)) {};
    });
    step ("one callback taken away", [&] { s.dm->removeAudioCallback (&s.two); return decltype (s.dm->initialise (0, 0, nullptr, false)) {}; });
    out.push_back ("a block\n" + s.drive (s.dm->getCurrentAudioDevice() ? s.dm->getCurrentAudioDevice()->getCurrentBufferSizeSamples() : 0));
    step ("the other kind taken away", [&] { s.dm->removeAudioDeviceType (s.kinds[1]); return decltype (s.dm->initialise (0, 0, nullptr, false)) {}; });
    step ("outputs only", [&] { return s.dm->initialise (0, 2, nullptr, true); });
}

template <typename SideT>
void fresh (std::vector<std::string>& out, int ins, int outs)
{
    SideT side;
    out.push_back (side.describe ("fresh, " + std::to_string (ins) + " in, " + std::to_string (outs) + " out", text (side.dm->initialise (ins, outs, nullptr, true))));
}

} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own device manager chooses, opens, keeps and calls made-up sound cards as JUCE's AudioDeviceManager does, step for step")
{
    // JUCE's answers kept a file per system (its test tone's sums rest on the system's
    // sines), within a millionth: the Mac's CI builds are optimised, this one isn't.
    std::vector<std::string> jo, ko;
    {
        KSide k;
        steps<KSide, kf::audio::DeviceSetup, kf::XmlElement> (k, ko, true);
    }
    for (auto [i, o] : { std::pair { 0, 2 }, { 2, 2 }, { 2, 0 }, { 0, 0 }, { 8, 8 } })
        fresh<KSide> (ko, i, o);
   #if KALIBRE_TESTS_ASK_JUCE
    {
        JSide j;
        steps<JSide, juce::AudioDeviceManager::AudioDeviceSetup, juce::XmlElement> (j, jo, true);
    }
    for (auto [i, o] : { std::pair { 0, 2 }, { 2, 2 }, { 2, 0 }, { 0, 0 }, { 8, 8 } })
        fresh<JSide> (jo, i, o);
    refs::keepNearOnThisSystem ("devices/manager", linesOf (jo));
   #endif
    const int apart = refs::differingNearOnThisSystem ("devices/manager", linesOf (ko), linesOf (jo));
    std::printf ("    device manager: %zu lines, %d apart from JUCE's\n", linesOf (ko).size(), apart);
    CHECK_EQ (apart, 0);
}

TEST ("stage 6 (0199, layer 7): Kalibre's own channel bits write and read Audio.xml's channels as JUCE's BigInteger does")
{
    // JUCE's answers kept (devices/channel-bits.txt): its BigInteger is the same everywhere.
    std::vector<std::string> ours, juces;
    for (const char* t : { "", "0", "1", "11", "101", "0011", "1x0 1", " 10", "111111111111111111111111111111111111111111111111111111111111111111111" })
    {
        const auto k = kf::audio::Channels::parse2 (t);
        std::string b = text (k.toString2()) + " " + std::to_string (k.countNumberOfSetBits()) + " " + std::to_string (k.getHighestBit());
        for (int bit : { 0, 1, 3, 70 }) b += k[bit] ? "1" : "0";
        ours.push_back (b);
       #if KALIBRE_TESTS_ASK_JUCE
        juce::BigInteger j;
        j.parseString (t, 2);
        std::string a = text (j.toString (2)) + " " + std::to_string (j.countNumberOfSetBits()) + " " + std::to_string (j.getHighestBit());
        for (int bit : { 0, 1, 3, 70 }) a += j[bit] ? "1" : "0";
        juces.push_back (a);
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    juce::BigInteger j;
   #endif
    kf::audio::Channels k;
    for (auto [start, count, on] : { std::tuple { 0, 2, true }, { 3, 4, true }, { 1, 1, false }, { 2, 1024, false }, { 0, 0, true }, { 5, 1, true } })
    {
        k.setRange (start, count, on);
        ours.push_back (text (k.toString2()));
       #if KALIBRE_TESTS_ASK_JUCE
        j.setRange (start, count, on);
        juces.push_back (text (j.toString (2)));
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepText ("devices/channel-bits.txt", refs::joined (juces));
   #endif
    CHECK_EQ (refs::differingWords ("devices/channel-bits.txt", ours), 0);
}

TEST ("stage 6 (0199, layer 7): the sound card chosen is kept in Audio.xml, as JUCE's device manager writes it, and chosen again at the next start")
{
    // Found on 16 December: nothing in Kalibre ever wrote Audio.xml, so the card chosen on the
    // Audio tab was forgotten at every launch. The engine now writes the manager's state there
    // whenever it changes; the next start reads it.
    const auto file = kf::folders::support().getChildFile ("Audio.xml");
    file.deleteFile();
    std::vector<std::string> log;
    auto kinds = [&]
    {
        std::vector<std::unique_ptr<kf::audio::DeviceType>> v;
        for (auto& k : world()) v.push_back (std::make_unique<KKind> (k, log));
        return v;
    };
    {
        kal::PluginManager plugins;
        kal::Engine engine (plugins);
        engine.startAudioWith (kinds(), false);
        CHECK_EQ (text (engine.devices().getAudioDeviceSetup().outputDeviceName), std::string ("Speakers"));
        auto setup = engine.devices().getAudioDeviceSetup();
        setup.outputDeviceName = "Interface";
        setup.sampleRate = 96000;
        CHECK (engine.devices().setAudioDeviceSetup (setup, true).isEmpty());
        kf::messages::runDispatchLoopUntil (200);
        CHECK (file.existsAsFile());
        const auto written = kf::parseXML (file);
        const auto wanted = engine.devices().createStateXml();
        CHECK (written != nullptr && wanted != nullptr);
        if (written != nullptr && wanted != nullptr)
        {
            std::printf ("  written: %s\n", text (written->toString()).c_str());
            CHECK_EQ (text (written->toString()), text (wanted->toString()));
            CHECK_EQ (text (written->getStringAttribute ("audioOutputDeviceName")), std::string ("Interface"));
        }
    }
    {
        kal::PluginManager plugins;
        kal::Engine engine (plugins);
        engine.startAudioWith (kinds(), false);
        const auto setup = engine.devices().getAudioDeviceSetup();
        std::printf ("  the next start: %s at %g\n", text (setup.outputDeviceName).c_str(), setup.sampleRate);
        CHECK_EQ (text (setup.outputDeviceName), std::string ("Interface"));
        CHECK_EQ (setup.sampleRate, 96000.0);
    }
    file.deleteFile();
}

//==============================================================================
// The Audio tab: Kalibre's own chooser and JUCE's AudioDeviceSelectorComponent, as Kalibre
// made it (no inputs at least, sixteen at most; two outputs at least, sixteen at most; MIDI
// inputs; stereo pairs; nothing hidden), each read as a list of what it shows: every control
// and the words naming it, where it is, what it offers and what's chosen.
namespace
{
struct Row { int y, x; std::string line; };

std::string rect (int x, int y, int w, int h) { return std::to_string (x) + "," + std::to_string (y) + " " + std::to_string (w) + "x" + std::to_string (h); }

template <typename Box>
std::string items (const Box& b)
{
    std::string t;
    for (int i = 0; i < b.getNumItems(); ++i) t += (i ? ", " : "") + text (b.getItemText (i)) + "=" + std::to_string (b.getItemId (i));
    return t;
}

std::vector<std::string> sorted (std::vector<Row> rows)
{
    std::stable_sort (rows.begin(), rows.end(), [] (auto& a, auto& b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    std::vector<std::string> v;
    for (auto& r : rows) v.push_back (r.line);
    return v;
}

#if KALIBRE_TESTS_ASK_JUCE
bool shownIn (juce::Component* c, juce::Component& top)
{
    for (; c != nullptr && c != &top; c = c->getParentComponent())
        if (! c->isVisible()) return false;
    return c == &top;
}

void everyChild (juce::Component& c, std::vector<juce::Component*>& out)
{
    for (auto* k : c.getChildren()) { out.push_back (k); everyChild (*k, out); }
}

std::vector<std::string> readJuce (juce::AudioDeviceSelectorComponent& sel)
{
    std::vector<juce::Component*> all;
    everyChild (sel, all);
    std::vector<Row> rows;
    auto area = [&] (juce::Component* c) { return sel.getLocalArea (c, c->getLocalBounds()); };
    juce::TextButton* test = nullptr;
    for (auto* c : all)
        if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && shownIn (b, sel) && b->getButtonText() == "Test") test = b;
    for (auto* c : all)
    {
        auto* l = dynamic_cast<juce::Label*> (c);
        if (l == nullptr || ! shownIn (l, sel)) continue;
        auto* named = l->getAttachedComponent();
        if (named == nullptr || ! shownIn (named, sel))
            continue;
        const auto words = text (l->getText());
        if (words == "MIDI Output:") continue;   // left out of Kalibre's: nothing in Kalibre plays to it
        const auto r = area (named);
        if (auto* cb = dynamic_cast<juce::ComboBox*> (named))
        {
            const bool beforeTest = test != nullptr && test->getY() == cb->getY() && test->getParentComponent() == cb->getParentComponent();
            std::string where = beforeTest ? "at " + std::to_string (r.getX()) + "," + std::to_string (r.getY()) + " height " + std::to_string (r.getHeight())
                                                 + ", ending " + std::to_string (test->getX() - cb->getRight()) + " before the Test button"
                                           : "at " + rect (r.getX(), r.getY(), r.getWidth(), r.getHeight());
            // The input's row: its meter where the Test button is above it.
            if (test != nullptr && ! beforeTest)
                for (auto* m : all)
                    if (m->getParentComponent() == cb->getParentComponent() && m->getNumChildComponents() == 0 && m->getY() == cb->getY() && m != cb
                        && dynamic_cast<juce::Label*> (m) == nullptr && shownIn (m, sel))
                        where = "at " + std::to_string (r.getX()) + "," + std::to_string (r.getY()) + " height " + std::to_string (r.getHeight())
                                + ", ending " + std::to_string (m->getX() - cb->getRight()) + " before the meter, as wide as the Test button: " + (m->getWidth() == test->getWidth() && m->getRight() == test->getRight() ? "yes" : "no");
            rows.push_back ({ r.getY(), r.getX(), "'" + words + "' drop-down " + where + ": " + items (*cb) + "; chosen " + std::to_string (cb->getSelectedId()) + " '" + text (cb->getText()) + "'" });
        }
        else
        {
            std::vector<juce::Component*> inside;
            everyChild (*named, inside);
            std::string ticks;
            for (auto* k : inside)
            {
                if (auto* t = dynamic_cast<juce::ToggleButton*> (k); t != nullptr && shownIn (t, sel))
                    ticks += (ticks.empty() ? "" : ", ") + text (t->getButtonText()) + (words == "Active MIDI inputs:" ? "" : t->getToggleState() ? " on" : " off");
                if (auto* none = dynamic_cast<juce::Label*> (k); none != nullptr && shownIn (none, sel)) ticks += text (none->getText());
            }
            rows.push_back ({ r.getY(), r.getX(), "'" + words + "' list at " + rect (r.getX(), r.getY(), r.getWidth(), r.getHeight()) + ": " + ticks });
        }
    }
    for (auto* c : all)
        if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && shownIn (b, sel))
        {
            const auto r = area (b);
            rows.push_back ({ r.getY(), r.getX() + 10000, "button '" + text (b->getButtonText()) + "'" + (b->isEnabled() ? "" : " (dimmed)")
                                + (b == test ? " ending at " + std::to_string (r.getRight()) + ", " + std::to_string (r.getY()) + " height " + std::to_string (r.getHeight())
                                             : " at " + rect (r.getX(), r.getY(), r.getWidth(), r.getHeight())) });
        }
    return sorted (rows);
}

#endif

std::vector<std::string> readOwn (kal::AudioSetup& a)
{
    std::vector<Row> rows;
    const auto labels = a.labelRows();
    auto nameAt = [&] (int y)
    {
        std::string n;
        for (auto& [w, ly] : labels) if (ly == y) n = text (w);
        return n;
    };
    auto r = [] (kf::ui::View& v) { const auto b = v.bounds(); return std::array<int, 4> { (int) b.x, (int) b.y, (int) b.w, (int) b.h }; };
    auto& test = a.testButton();
    auto& meter = a.levelMeter();
    const auto t = r (test);
    for (auto* cb : { &a.kindBox(), &a.outputBox(), &a.inputBox(), &a.rateBox(), &a.sizeBox() })
    {
        if (! cb->isVisible()) continue;
        const auto b = r (*cb);
        std::string where = "at " + rect (b[0], b[1], b[2], b[3]);
        if (test.isVisible() && t[1] == b[1])
            where = "at " + std::to_string (b[0]) + "," + std::to_string (b[1]) + " height " + std::to_string (b[3]) + ", ending " + std::to_string (t[0] - (b[0] + b[2])) + " before the Test button";
        else if (meter.isVisible() && (int) meter.bounds().y == b[1])
        {
            const auto m = r (meter);
            where = "at " + std::to_string (b[0]) + "," + std::to_string (b[1]) + " height " + std::to_string (b[3]) + ", ending " + std::to_string (m[0] - (b[0] + b[2]))
                    + " before the meter, as wide as the Test button: " + (m[2] == t[2] && m[0] + m[2] == t[0] + t[2] ? "yes" : "no");
        }
        rows.push_back ({ b[1], b[0], "'" + nameAt (b[1]) + "' drop-down " + where + ": " + items (*cb) + "; chosen " + std::to_string (cb->getSelectedId()) + " '" + text (cb->getText()) + "'" });
    }
    for (auto* list : { &a.outputChannels(), &a.inputChannels(), &a.midiInputs() })
    {
        if (! list->isVisible()) continue;
        const auto b = r (*list);
        const auto words = nameAt (b[1]);
        std::string ticks;
        for (int i = 0; i < list->size(); ++i)
            ticks += (i ? ", " : "") + text (list->tick (i)->getButtonText()) + (words == "Active MIDI inputs:" ? "" : list->tick (i)->getToggleState() ? " on" : " off");
        ticks += text (list->noneText());
        rows.push_back ({ b[1], b[0], "'" + words + "' list at " + rect (b[0], b[1], b[2], b[3]) + ": " + ticks });
    }
    for (auto* button : { &test, &a.bluetoothButton() })
        if (button->isVisible())
        {
            const auto b = r (*button);
            rows.push_back ({ b[1], b[0] + 10000, "button '" + text (button->getButtonText()) + "'" + (button->isEnabledItself() ? "" : " (dimmed)")
                                 + (button == &test ? " ending at " + std::to_string (b[0] + b[2]) + ", " + std::to_string (b[1]) + " height " + std::to_string (b[3])
                                                    : " at " + rect (b[0], b[1], b[2], b[3])) });
        }
    return sorted (rows);
}
// The MIDI inputs' list is as tall as this machine has ports (CI's Mac has none): its
// own place is kept, and what's below it is placed from its bottom.
std::vector<std::string> machineFree (const std::vector<std::string>& rows)
{
    std::vector<std::string> out;
    int bottom = -1;
    for (auto& r : rows)
    {
        if (r.rfind ("'Active MIDI inputs:' list at ", 0) == 0)
        {
            int x = 0, y = 0, w = 0, h = 0;
            if (std::sscanf (r.c_str() + 30, "%d,%d %dx%d", &x, &y, &w, &h) == 4) bottom = y + h;
            out.push_back ("'Active MIDI inputs:' list at " + std::to_string (x) + "," + std::to_string (y) + ", " + std::to_string (w) + " wide");
            continue;
        }
        const auto at = r.find (" at ");
        int x = 0, y = 0, w = 0, h = 0;
        if (bottom >= 0 && at != std::string::npos && std::sscanf (r.c_str() + at + 4, "%d,%d %dx%d", &x, &y, &w, &h) == 4)
        {
            const auto rest = r.find (' ', r.find ('x', at + 4));
            out.push_back (r.substr (0, at) + " at " + std::to_string (x) + ", " + std::to_string (y - bottom) + " below the MIDI list, "
                           + std::to_string (w) + "x" + std::to_string (h) + (rest == std::string::npos ? std::string() : r.substr (rest)));
            continue;
        }
        out.push_back (r);
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 7): the Audio tab's own chooser shows, offers and changes what JUCE's device chooser did, in the same places, on made-up sound cards")
{
    // What JUCE's chooser showed at each step, the setup it chose and the cards' calls, kept a
    // file per system (devices/audio-tab-mac.txt: JUCE's chooser is each system's own).
    std::vector<std::string> klog, ours, juces;
    kf::audio::DeviceManager kdm;
    for (auto& k : world()) kdm.addAudioDeviceType (std::make_unique<KKind> (k, klog));
    kdm.initialise (2, 2, nullptr, true);
    kal::ownmidi::Inputs midi ([] (const kf::String&, const kf::midi::Message&) {});
    kal::AudioSetup own (kdm, &midi);
    own.setBounds (0, 0, 520, 700);
   #if KALIBRE_TESTS_ASK_JUCE
    std::vector<std::string> jlog;
    juce::AudioDeviceManager jdm;
    for (auto& k : world()) jdm.addAudioDeviceType (std::make_unique<JKind> (k, jlog));
    jdm.initialise (2, 2, nullptr, true);
    juce::AudioDeviceSelectorComponent jsel (jdm, 0, 16, 2, 16, true, true, true, false);
    jsel.setBounds (0, 0, 520, 700);
   #endif
    auto settle = [] { kf::messages::runDispatchLoopUntil (150); };
    settle();

    int steps = 0;
    auto story = [&] (std::vector<std::string>& to, const std::string& what, const std::vector<std::string>& rows, const std::string& chose, std::vector<std::string>& log)
    {
        to.push_back (std::to_string (steps) + ". " + what);
        for (auto& r : machineFree (rows)) to.push_back ("  " + r);
        to.push_back ("  chose " + chose);
        for (auto& l : log) to.push_back ("  card: " + l);
        log.clear();
    };
    auto look = [&] (const std::string& what)
    {
        own.resized();
        const auto ks = kdm.getAudioDeviceSetup();
        story (ours, what, readOwn (own), text (ks.outputDeviceName) + " / " + text (ks.inputDeviceName) + " at " + num (ks.sampleRate) + ", " + std::to_string (ks.bufferSize) + ", outs " + text (ks.outputChannels.toString2()) + ", ins " + text (ks.inputChannels.toString2()), klog);
       #if KALIBRE_TESTS_ASK_JUCE
        jsel.resized();
        const auto js = jdm.getAudioDeviceSetup();
        story (juces, what, readJuce (jsel), text (js.outputDeviceName) + " / " + text (js.inputDeviceName) + " at " + num (js.sampleRate) + ", " + std::to_string (js.bufferSize) + ", outs " + text (js.outputChannels.toString (2)) + ", ins " + text (js.inputChannels.toString (2)), jlog);
       #endif
        ++steps;
    };
   #if KALIBRE_TESTS_ASK_JUCE
    auto jbox = [&] (const std::string& label) -> juce::ComboBox*
    {
        std::vector<juce::Component*> all;
        everyChild (jsel, all);
        for (auto* c : all)
            if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && text (l->getText()) == label)
                return dynamic_cast<juce::ComboBox*> (l->getAttachedComponent());
        return nullptr;
    };
    auto jtick = [&] (const std::string& label, int row) -> juce::ToggleButton*
    {
        std::vector<juce::Component*> all, inside;
        everyChild (jsel, all);
        for (auto* c : all)
            if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && text (l->getText()) == label && l->getAttachedComponent() != nullptr)
                everyChild (*l->getAttachedComponent(), inside);
        int i = 0;
        for (auto* k : inside)
            if (auto* t = dynamic_cast<juce::ToggleButton*> (k)) if (i++ == row) return t;
        return nullptr;
    };
   #endif
    auto choose = [&] (const std::string& label, kal::theme::ComboBox& mine, int id)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        if (auto* b = jbox (label)) b->setSelectedId (id, juce::sendNotificationSync);
       #endif
        mine.setSelectedId (id, kf::ui::ComboBox::Notify::sync);
        settle();
        look ("'" + label + "' set to " + std::to_string (id));
    };
    auto tick = [&] (const std::string& label, kal::AudioSetup::Ticks& mine, int row)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        if (auto* t = jtick (label, row)) t->triggerClick();
       #endif
        if (auto* t = mine.tick (row)) t->triggerClick();
        settle();
        look ("'" + label + "' row " + std::to_string (row) + " clicked");
    };

    look ("as it opens");
    choose ("Output:", own.outputBox(), 2);             // the interface
    choose ("Sample rate:", own.rateBox(), 96000);
    choose ("Audio buffer size:", own.sizeBox(), 128);
    tick ("Active output channels:", own.outputChannels(), 1);
    tick ("Active input channels:", own.inputChannels(), 1);
    tick ("Active output channels:", own.outputChannels(), 0);
    tick ("Active output channels:", own.outputChannels(), 1);   // the last pair on: stays, two outputs at least
    choose ("Input:", own.inputBox(), -1);              // << none >>
    choose ("Input:", own.inputBox(), 2);               // the mic
    choose ("Output:", own.outputBox(), -1);            // nothing
    choose ("Output:", own.outputBox(), 1);             // the speakers again
    choose ("Audio device type:", own.kindBox(), 2);    // the other kind: one device both ways
    choose ("Device:", own.outputBox(), 1);
    choose ("Audio device type:", own.kindBox(), 1);

    const auto kept = refs::juceWordsOnThisSystem ("devices/audio-tab", juces);
    int apart = 0;
    for (size_t i = 0; i < std::max (ours.size(), kept.size()); ++i)
    {
        const auto a = i < kept.size() ? kept[i] : std::string ("(nothing)"), b = i < ours.size() ? ours[i] : std::string ("(nothing)");
        if (a != b && ++apart <= 12) std::printf ("   JUCE's: %s\n    own's: %s\n", a.c_str(), b.c_str());
    }
    std::printf ("    Audio tab: %d steps, %zu lines, %d apart from JUCE's\n", steps, ours.size(), apart);
    CHECK_EQ (apart, 0);

    // The MIDI inputs: the system's ports, each named (and named as JUCE's names them).
    std::string km;
    for (auto& p : midi.ports())
    {
        CHECK (! p.name.isEmpty());
        km += text (p.name) + "; ";
    }
   #if KALIBRE_TESTS_ASK_JUCE
    std::string jm;
    for (auto& d : juce::MidiInput::getAvailableDevices()) jm += text (d.name) + "; ";
    std::printf ("  MIDI inputs: JUCE's %s| own's %s\n", jm.c_str(), km.c_str());
    CHECK_EQ (km, jm);
   #endif
}
