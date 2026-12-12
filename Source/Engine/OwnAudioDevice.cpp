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
    Device (const String& name, const ca::Device& d) : AudioIODevice (name, owndevices::typeName), info (d) {}
    ~Device() override { close(); }

    StringArray getOutputChannelNames() override { return toStrings (info.outNames); }
    StringArray getInputChannelNames() override { return toStrings (info.inNames); }
    Array<double> getAvailableSampleRates() override { Array<double> a; for (double r : info.rates) a.add (r); return a; }
    Array<int> getAvailableBufferSizes() override { Array<int> a; for (int s : info.bufferSizes) a.add (s); return a; }
    int getDefaultBufferSize() override { return ca::defaultBufferSize (info); }

    String open (const BigInteger& inputs, const BigInteger& outputs, double rate, int bufferSize) override
    {
        close();
        const auto error = stream.open (info.id, rate > 0 ? rate : info.rate, bufferSize > 0 ? bufferSize : getDefaultBufferSize());
        lastError = String::fromUTF8 (error.c_str());
        if (lastError.isNotEmpty()) return lastError;
        activeIns = inputs;
        activeIns.setRange (stream.numIns(), 1024, false);   // only channels it has
        activeOuts = outputs;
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
    ca::Device info;
    ca::Stream stream;
    BigInteger activeIns, activeOuts;
    std::vector<int> inMap, outMap;
    std::vector<const float*> insNow;
    std::vector<float*> outsNow;
    std::atomic<AudioIODeviceCallback*> callback { nullptr };
    String lastError;
};

class Type final : public AudioIODeviceType
{
public:
    Type() : AudioIODeviceType (owndevices::typeName) {}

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
        // One device for both, for now: the output's if there's one (a separate input device,
        // which JUCE joins to it in an aggregate device, isn't done yet).
        if (o >= 0) return new Device (outputName, all[outs[(size_t) o]]);
        if (i >= 0) return new Device (inputName, all[ins[(size_t) i]]);
        return nullptr;
    }

private:
    std::vector<ca::Device> all;
    std::vector<size_t> ins, outs;
    StringArray inNames, outNames;
    bool scanned = false;
};
} // namespace
#endif

std::unique_ptr<AudioIODeviceType> makeType()
{
   #if JUCE_MAC
    return std::make_unique<Type>();
   #else
    return nullptr;
   #endif
}

} // namespace kal::owndevices
