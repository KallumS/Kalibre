#include "OwnAudioDevice.h"

#if JUCE_MAC
#include "CoreAudio.h"
#include <os/workgroup.h>

// JUCE's own, from its Mac workgroup code. JUCE builds it as Objective-C++, where
// os_workgroup_t is a pointer to OS_os_workgroup; here, in C++, it's os_workgroup_s:
// declared by the name it was built with, so the two meet.
struct OS_os_workgroup;
namespace juce { AudioWorkgroup makeRealAudioWorkgroup (OS_os_workgroup*); }
#endif

#include <cstdlib>

using namespace juce;

namespace kal::owndevices
{

bool wanted()
{
   #if JUCE_MAC
    const char* v = std::getenv ("KALIBRE_OWN_DEVICES");
    return v != nullptr && (String (v) == "on" || String (v) == "1");
   #else
    return false;
   #endif
}

#if JUCE_MAC
namespace
{
namespace ca = kf::coreaudio;

StringArray toStrings (const std::vector<std::string>& v)
{
    StringArray s;
    for (auto& x : v) s.add (String::fromUTF8 (x.c_str()));
    return s;
}

class Device final : public AudioIODevice
{
public:
    Device (const String& name, const ca::Device& d) : AudioIODevice (name, owndevices::typeName), info (d), inInfo (d) { listen(); }
    // Outputs on one, inputs on another: joined when opened, as JUCE does.
    Device (const String& name, const ca::Device& out, const ca::Device& in)
        : AudioIODevice (name, owndevices::typeName), info (out), inInfo (in), joined (out.id != in.id) { listen(); }
    ~Device() override
    {
        alive.reset();
        close();
    }

    StringArray getOutputChannelNames() override { return withOutputs ? toStrings (info.outNames) : StringArray(); }
    StringArray getInputChannelNames() override { return withInputs ? toStrings (inInfo.inNames) : StringArray(); }
    Array<double> getAvailableSampleRates() override
    {
        Array<double> a;
        for (double r : joined ? ca::sharedRates (info, inInfo) : info.rates) a.add (r);
        return a;
    }
    Array<int> getAvailableBufferSizes() override
    {
        Array<int> a;
        for (int s : joined ? ca::sharedBufferSizes (info, inInfo) : info.bufferSizes) a.add (s);
        return a;
    }
    int getDefaultBufferSize() override
    {
        const auto sizes = getAvailableBufferSizes();
        return sizes.isEmpty() ? 512 : jlimit (sizes.getFirst(), sizes.getLast(), 512);
    }
    // As JUCE's: a device made for outputs only shows no inputs, and the other way round.
    bool withOutputs = true, withInputs = true;

    String open (const BigInteger& inputs, const BigInteger& outputs, double rate, int bufferSize) override
    {
        close();
        const auto error = joined ? stream.open (info.id, inInfo.id, rate > 0 ? rate : info.rate, bufferSize > 0 ? bufferSize : getDefaultBufferSize())
                                  : stream.open (info.id, rate > 0 ? rate : info.rate, bufferSize > 0 ? bufferSize : getDefaultBufferSize());
        lastError = String::fromUTF8 (error.c_str());
        if (lastError.isNotEmpty()) return lastError;
        activeIns = withInputs ? inputs : BigInteger();
        if (! withOutputs) activeOuts.clear();
        activeIns.setRange (stream.numIns(), 1024, false);   // only channels it has
        activeOuts = withOutputs ? outputs : BigInteger();
        activeOuts.setRange (stream.numOuts(), 1024, false);
        // Which of the device's channels the callback sees, in order, as JUCE gives only the active ones.
        inMap.clear();
        outMap.clear();
        for (int c = 0; c < stream.numIns(); ++c) if (activeIns[c]) inMap.push_back (c);
        for (int c = 0; c < stream.numOuts(); ++c) if (activeOuts[c]) outMap.push_back (c);
        insNow.assign (inMap.size() + 1, nullptr);
        outsNow.assign (outMap.size() + 1, nullptr);
        return {};
    }

    void close() override
    {
        stop();
        stream.close();
    }

    int getXRunCount() const noexcept override { return stream.overloads(); }

    // What happened to it while open, dealt with on the message thread as JUCE's does:
    // gone, it's quiet and says so; its rate changed by another app, it starts again at that rate.
    void listen()
    {
        stream.onEvent ([this, token = std::weak_ptr<bool> (alive)] (ca::Stream::Event e)
        {
            MessageManager::callAsync ([this, token, e]
            {
                if (token.expired()) return;
                if (e == ca::Stream::Event::gone)
                {
                    auto* cb = callback.exchange (nullptr);
                    if (cb != nullptr) { cb->audioDeviceError ("The audio device " + getName() + " was unplugged."); cb->audioDeviceStopped(); }
                    return;
                }
                auto* cb = callback.load();
                if (cb == nullptr || ! stream.isOpen()) return;
                const double rate = stream.rate();
                const int size = stream.bufferSize();
                const auto ins = activeIns, outs = activeOuts;
                close();
                if (open (ins, outs, rate, size).isEmpty()) start (cb);
                else cb->audioDeviceError (lastError);
            });
        });
    }

    bool isOpen() override { return stream.isOpen(); }

    void start (AudioIODeviceCallback* cb) override
    {
        if (cb == nullptr || ! stream.isOpen()) return;
        stop();
        cb->audioDeviceAboutToStart (this);
        callback.store (cb);
        stream.start ([this] (const float* const* ins, int, float* const* outs, int, int n)
        {
            for (size_t i = 0; i < inMap.size(); ++i) insNow[i] = ins[(size_t) inMap[i]];
            for (size_t i = 0; i < outMap.size(); ++i) outsNow[i] = outs[(size_t) outMap[i]];
            if (auto* c = callback.load())
                c->audioDeviceIOCallbackWithContext (insNow.data(), (int) inMap.size(), outsNow.data(), (int) outMap.size(), n, {});
        });
    }

    void stop() override
    {
        auto* cb = callback.exchange (nullptr);
        stream.stop();   // the device's thread has left the callback once this returns
        if (cb != nullptr) cb->audioDeviceStopped();
    }

    bool isPlaying() override { return stream.isPlaying() && callback.load() != nullptr; }
    String getLastError() override { return lastError; }
    int getCurrentBufferSizeSamples() override { return stream.bufferSize(); }
    double getCurrentSampleRate() override { return stream.rate(); }
    int getCurrentBitDepth() override { return 32; }
    BigInteger getActiveOutputChannels() const override { return activeOuts; }
    BigInteger getActiveInputChannels() const override { return activeIns; }
    int getOutputLatencyInSamples() override { return stream.outputLatency(); }
    int getInputLatencyInSamples() override { return stream.inputLatency(); }

    AudioWorkgroup getWorkgroup() const override
    {
        auto* wg = static_cast<os_workgroup_t> (stream.copyWorkgroup());
        if (wg == nullptr) return {};
        auto w = makeRealAudioWorkgroup (reinterpret_cast<OS_os_workgroup*> (wg));
        os_release (wg);
        return w;
    }

    ca::Stream& raw() { return stream; }   // tests

private:
    ca::Device info, inInfo;
    bool joined = false;
    ca::Stream stream;
    BigInteger activeIns, activeOuts;
    std::vector<int> inMap, outMap;
    std::vector<const float*> insNow;
    std::vector<float*> outsNow;
    std::atomic<AudioIODeviceCallback*> callback { nullptr };
    String lastError;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

class Type final : public AudioIODeviceType
{
public:
    Type() : AudioIODeviceType (owndevices::typeName)
    {
        // A device plugged in or out: listed again, and the device manager told (it moves
        // to another if the one playing went), on the message thread, as JUCE's does.
        watch = ca::watchDevices ([token = std::weak_ptr<bool> (alive), this]
        {
            MessageManager::callAsync ([token, this]
            {
                if (token.expired()) return;
                scanForDevices();
                callDeviceChangeListeners();
            });
        });
    }
    ~Type() override
    {
        alive.reset();
        watch.reset();
    }

    void scanForDevices() override
    {
        all = ca::devices();
        ins.clear(); outs.clear(); inNames.clear(); outNames.clear();
        for (size_t i = 0; i < all.size(); ++i)
        {
            const auto name = String::fromUTF8 (all[i].name.c_str());
            if (all[i].ins > 0) { ins.push_back (i); inNames.add (name); }
            if (all[i].outs > 0) { outs.push_back (i); outNames.add (name); }
        }
        // Two with the same name told apart as JUCE does: "Name (1)", "Name (2)".
        inNames.appendNumbersToDuplicates (false, true);
        outNames.appendNumbersToDuplicates (false, true);
        scanned = true;
    }

    StringArray getDeviceNames (bool wantInputs) const override { return wantInputs ? inNames : outNames; }

    int getDefaultDeviceIndex (bool forInput) const override
    {
        const auto id = forInput ? ca::defaultInput() : ca::defaultOutput();
        const auto& list = forInput ? ins : outs;
        for (size_t k = 0; k < list.size(); ++k) if (all[list[k]].id == id) return (int) k;
        return 0;
    }

    int getIndexOfDevice (AudioIODevice* d, bool asInput) const override
    {
        if (d == nullptr) return -1;
        return (asInput ? inNames : outNames).indexOf (d->getName());
    }

    bool hasSeparateInputsAndOutputs() const override { return true; }

    AudioIODevice* createDevice (const String& outputName, const String& inputName) override
    {
        if (! scanned) scanForDevices();
        const int o = outNames.indexOf (outputName), i = inNames.indexOf (inputName);
        // Both: joined in a private aggregate device when opened, as JUCE does (one device if
        // they're the same). One alone: only its direction, as JUCE's.
        if (o >= 0 && i >= 0)
            return new Device (outputName, all[outs[(size_t) o]], all[ins[(size_t) i]]);
        if (o >= 0) { auto* d = new Device (outputName, all[outs[(size_t) o]]); d->withInputs = false; return d; }
        if (i >= 0) { auto* d = new Device (inputName, all[ins[(size_t) i]]); d->withOutputs = false; return d; }
        return nullptr;
    }

private:
    std::vector<ca::Device> all;
    std::vector<size_t> ins, outs;
    StringArray inNames, outNames;
    bool scanned = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    std::shared_ptr<void> watch;
};
} // namespace
#endif

void simulateRateChange (AudioIODevice& d)
{
   #if JUCE_MAC
    if (auto* own = dynamic_cast<Device*> (&d)) own->raw().simulate (ca::Stream::Event::rateChanged);
   #else
    juce::ignoreUnused (d);
   #endif
}

std::unique_ptr<AudioIODeviceType> makeType()
{
   #if JUCE_MAC
    return std::make_unique<Type>();
   #else
    return nullptr;
   #endif
}

} // namespace kal::owndevices
