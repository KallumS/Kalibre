// Stage 6 (0199), layer 7, piece 5b: Kalibre's own device manager held to JUCE's
// AudioDeviceManager while JUCE is still there. The same made-up sound cards on
// both sides (one description, two shapes), the same steps, and after each one
// every answer listed: the kind and device chosen, the setup, Audio.xml, every
// call the devices were given and every call the callbacks heard, with the
// sound they made. Every line must be the same.

#include "Check.h"
#include "DeviceManager.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace
{

std::string text (const juce::String& s) { return s.toStdString(); }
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

struct JHeard final : juce::AudioIODeviceCallback, Heard
{
    JHeard (std::vector<std::string>& l, int i) : Heard { l, i } {}
    void audioDeviceIOCallbackWithContext (const float* const* i, int ni, float* const* o, int no, int n, const juce::AudioIODeviceCallbackContext&) override { block (i, ni, o, no, n); }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { started (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples(), d->getActiveInputChannels().countNumberOfSetBits(), d->getActiveOutputChannels().countNumberOfSetBits()); }
    void audioDeviceStopped() override { log.push_back ("callback " + std::to_string (id) + ": stopped"); }
    void audioDeviceError (const juce::String& e) override { log.push_back ("callback " + std::to_string (id) + ": error " + e.toStdString()); }
};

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
    if constexpr (std::is_same_v<Setup, juce::AudioDeviceManager::AudioDeviceSetup>)
        r += ", ins " + text (s.inputChannels.toString (2)) + " outs " + text (s.outputChannels.toString (2));
    else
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

using JSide = Side<juce::AudioDeviceManager, JKind, JDevice, JHeard>;
using KSide = Side<kf::audio::DeviceManager, KKind, KDevice, KHeard>;

struct Lines
{
    std::vector<std::string> juce, own;
    void add (const std::string& j, const std::string& k) { juce.push_back (j); own.push_back (k); }
    int differ (const char* what) const
    {
        int n = 0;
        for (size_t i = 0; i < juce.size(); ++i)
            if (juce[i] != own[i])
            {
                if (n < 6)
                {
                    size_t a = 0, b = 0;
                    for (;;)
                    {
                        const auto ea = juce[i].find ('\n', a), eb = own[i].find ('\n', b);
                        const auto la = juce[i].substr (a, ea == std::string::npos ? std::string::npos : ea - a);
                        const auto lb = own[i].substr (b, eb == std::string::npos ? std::string::npos : eb - b);
                        if (la != lb || ea == std::string::npos || eb == std::string::npos)
                        {
                            std::printf ("    differ in step %d:\n      JUCE's: %s\n      own:    %s\n", (int) i, la.c_str(), lb.c_str());
                            break;
                        }
                        a = ea + 1; b = eb + 1;
                    }
                }
                ++n;
            }
        std::printf ("    %s: %d steps, %d differ\n", what, (int) juce.size(), n);
        return n;
    }
};

template <typename SideT, typename SetupT, typename XmlT>
void steps (SideT& s, std::vector<std::string>& out, bool withTypeChange)
{
    auto step = [&] (const std::string& name, auto&& f) { const auto e = f(); out.push_back (s.describe (name, text (e))); };

    step ("defaults, two ins and two outs", [&] { return s.dm->initialise (2, 2, nullptr, true); });
    step ("two callbacks", [&] { s.dm->addAudioCallback (&s.one); s.dm->addAudioCallback (&s.two); return decltype (s.dm->initialise (0, 0, nullptr, false)) {}; });
    out.push_back ("a block\n" + s.drive (s.dm->getCurrentAudioDevice() ? s.dm->getCurrentAudioDevice()->getCurrentBufferSizeSamples() : 0));
    out.push_back ("a block twice as long as the device said, and a bit\n" + s.drive (2 * (s.dm->getCurrentAudioDevice() ? s.dm->getCurrentAudioDevice()->getCurrentBufferSizeSamples() : 0) + 5));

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

void fresh (std::vector<std::string>& jo, std::vector<std::string>& ko, int ins, int outs)
{
    JSide j;
    KSide k;
    jo.push_back (j.describe ("fresh, " + std::to_string (ins) + " in, " + std::to_string (outs) + " out", text (j.dm->initialise (ins, outs, nullptr, true))));
    ko.push_back (k.describe ("fresh, " + std::to_string (ins) + " in, " + std::to_string (outs) + " out", text (k.dm->initialise (ins, outs, nullptr, true))));
}

} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own device manager chooses, opens, keeps and calls made-up sound cards as JUCE's AudioDeviceManager does, step for step")
{
    std::vector<std::string> jo, ko;
    {
        JSide j;
        KSide k;
        steps<JSide, juce::AudioDeviceManager::AudioDeviceSetup, juce::XmlElement> (j, jo, true);
        steps<KSide, kf::audio::DeviceSetup, kf::XmlElement> (k, ko, true);
    }
    for (auto [i, o] : { std::pair { 0, 2 }, { 2, 2 }, { 2, 0 }, { 0, 0 }, { 8, 8 } })
        fresh (jo, ko, i, o);

    Lines lines;
    CHECK_EQ (jo.size(), ko.size());
    for (size_t i = 0; i < std::min (jo.size(), ko.size()); ++i) lines.add (jo[i], ko[i]);
    CHECK_EQ (lines.differ ("device manager"), 0);
}

TEST ("stage 6 (0199, layer 7): Kalibre's own channel bits write and read Audio.xml's channels as JUCE's BigInteger does")
{
    Lines lines;
    for (const char* t : { "", "0", "1", "11", "101", "0011", "1x0 1", " 10", "111111111111111111111111111111111111111111111111111111111111111111111" })
    {
        juce::BigInteger j;
        j.parseString (t, 2);
        const auto k = kf::audio::Channels::parse2 (t);
        std::string a = text (j.toString (2)) + " " + std::to_string (j.countNumberOfSetBits()) + " " + std::to_string (j.getHighestBit());
        std::string b = text (k.toString2()) + " " + std::to_string (k.countNumberOfSetBits()) + " " + std::to_string (k.getHighestBit());
        for (int bit : { 0, 1, 3, 70 }) { a += j[bit] ? "1" : "0"; b += k[bit] ? "1" : "0"; }
        lines.add (a, b);
    }
    for (auto [start, count, on] : { std::tuple { 0, 2, true }, { 3, 4, true }, { 1, 1, false }, { 2, 1024, false }, { 0, 0, true }, { 5, 1, true } })
    {
        static juce::BigInteger j;
        static kf::audio::Channels k;
        j.setRange (start, count, on);
        k.setRange (start, count, on);
        lines.add (text (j.toString (2)), text (k.toString2()));
    }
    CHECK_EQ (lines.differ ("channel bits"), 0);
}
