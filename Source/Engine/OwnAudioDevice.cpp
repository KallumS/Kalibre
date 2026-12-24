#include "Maths.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnAudioDevice.h"
#include "Messages.h"

#if KF_MAC
#include "CoreAudio.h"
#endif

#if KF_LINUX
#if KF_HAS_ALSA
#include "Alsa.h"
#endif
#include "Jack.h"
#endif

#if KF_WINDOWS
#include "Wasapi.h"
#endif

#include <algorithm>
#include <cstdlib>

using kf::String;
using Names = std::vector<kf::String>;
using kf::audio::Channels;

namespace
{
// StringArray's indexOf and [], as the cards used them: -1 when it isn't there, empty past the ends.
[[maybe_unused]] int nameIndex (const Names& names, const String& s)
{
    const auto it = std::find (names.begin(), names.end(), s);
    return it == names.end() ? -1 : (int) (it - names.begin());
}
[[maybe_unused]] String at (const Names& names, int i) { return i >= 0 && i < (int) names.size() ? names[(size_t) i] : String(); }
} // namespace

namespace kal::owndevices
{

#if KF_MAC
namespace
{
namespace ca = kf::coreaudio;

Names toStrings (const std::vector<std::string>& v)
{
    Names s;
    for (auto& x : v) s.push_back (String::fromUTF8 (x.c_str()));
    return s;
}

class Device final : public kf::audio::Device
{
public:
    Device (const String& name, const ca::Device& d) : kf::audio::Device (name, owndevices::typeName), info (d), inInfo (d) { listen(); }
    // Outputs on one, inputs on another: joined when opened, as JUCE does.
    Device (const String& name, const ca::Device& out, const ca::Device& in)
        : kf::audio::Device (name, owndevices::typeName), info (out), inInfo (in), joined (out.id != in.id) { listen(); }
    ~Device() override
    {
        alive.reset();
        close();
    }

    Names getOutputChannelNames() override { return withOutputs ? toStrings (info.outNames) : Names(); }
    Names getInputChannelNames() override { return withInputs ? toStrings (inInfo.inNames) : Names(); }
    std::vector<double> getAvailableSampleRates() override
    {
        std::vector<double> a;
        for (double r : joined ? ca::sharedRates (info, inInfo) : info.rates) a.push_back (r);
        return a;
    }
    std::vector<int> getAvailableBufferSizes() override
    {
        std::vector<int> a;
        for (int s : joined ? ca::sharedBufferSizes (info, inInfo) : ca::bufferSizes (info)) a.push_back (s);
        return a;
    }
    int getDefaultBufferSize() override
    {
        const auto sizes = getAvailableBufferSizes();
        return sizes.empty() ? 512 : kf::limit (sizes.front(), sizes.back(), 512);
    }
    // As JUCE's: a device made for outputs only shows no inputs, and the other way round.
    bool withOutputs = true, withInputs = true;

    String open (const Channels& inputs, const Channels& outputs, double rate, int bufferSize) override
    {
        close();
        const auto error = joined ? stream.open (info.id, inInfo.id, rate > 0 ? rate : info.rate, bufferSize > 0 ? bufferSize : getDefaultBufferSize())
                                  : stream.open (info.id, rate > 0 ? rate : info.rate, bufferSize > 0 ? bufferSize : getDefaultBufferSize());
        lastError = String::fromUTF8 (error.c_str());
        if (lastError.isNotEmpty()) return lastError;
        activeIns = withInputs ? inputs : Channels();
        if (! withOutputs) activeOuts.clear();
        activeIns.setRange (stream.numIns(), 1024, false);   // only channels it has
        activeOuts = withOutputs ? outputs : Channels();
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
            kf::messages::post ([this, token, e]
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

    void start (kf::audio::DeviceCallback* cb) override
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
                c->audioDeviceIOCallback (insNow.data(), (int) inMap.size(), outsNow.data(), (int) outMap.size(), n);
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
    // Not opened yet, the rate it's at: the one it's opened at when none was ever chosen (0229).
    double getCurrentSampleRate() override { return stream.isOpen() ? stream.rate() : info.rate; }
    int getCurrentBitDepth() override { return 32; }
    Channels getActiveOutputChannels() const override { return activeOuts; }
    Channels getActiveInputChannels() const override { return activeIns; }
    int getOutputLatencyInSamples() override { return stream.outputLatency(); }
    int getInputLatencyInSamples() override { return stream.inputLatency(); }

    void* copyWorkgroup() const override { return stream.copyWorkgroup(); }

    ca::Stream& raw() { return stream; }   // tests

private:
    ca::Device info, inInfo;
    bool joined = false;
    ca::Stream stream;
    Channels activeIns, activeOuts;
    std::vector<int> inMap, outMap;
    std::vector<const float*> insNow;
    std::vector<float*> outsNow;
    std::atomic<kf::audio::DeviceCallback*> callback { nullptr };
    String lastError;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

class Type final : public kf::audio::DeviceType
{
public:
    Type() : kf::audio::DeviceType (owndevices::typeName)
    {
        // A device plugged in or out: listed again, and the device manager told (it moves
        // to another if the one playing went), on the message thread, as JUCE's does.
        watch = ca::watchDevices ([token = std::weak_ptr<bool> (alive), this]
        {
            kf::messages::post ([token, this]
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
            if (all[i].ins > 0) { ins.push_back (i); inNames.push_back (name); }
            if (all[i].outs > 0) { outs.push_back (i); outNames.push_back (name); }
        }
        // Two with the same name told apart as JUCE does: "Name (1)", "Name (2)".
        kf::audio::numberDuplicates (inNames, true);
        kf::audio::numberDuplicates (outNames, true);
        scanned = true;
    }

    Names getDeviceNames (bool wantInputs) const override { return wantInputs ? inNames : outNames; }

    int getDefaultDeviceIndex (bool forInput) const override
    {
        const auto id = forInput ? ca::defaultInput() : ca::defaultOutput();
        const auto& list = forInput ? ins : outs;
        for (size_t k = 0; k < list.size(); ++k) if (all[list[k]].id == id) return (int) k;
        return 0;
    }

    int getIndexOfDevice (kf::audio::Device* d, bool asInput) const override
    {
        if (d == nullptr) return -1;
        return nameIndex (asInput ? inNames : outNames, d->getName());
    }

    bool hasSeparateInputsAndOutputs() const override { return true; }

    std::unique_ptr<kf::audio::Device> createDevice (const String& outputName, const String& inputName) override
    {
        if (! scanned) scanForDevices();
        // An empty name asks for none: never a device that has no name for the moment (a joined
        // device being taken down, range 0 to 0, on CI's Mac in Builds 913 and 914: joined to it,
        // an output offered only 15 samples).
        const int o = outputName.isEmpty() ? -1 : nameIndex (outNames, outputName);
        const int i = inputName.isEmpty() ? -1 : nameIndex (inNames, inputName);
        // Both: joined in a private aggregate device when opened, as JUCE does (one device if
        // they're the same). One alone: only its direction, as JUCE's.
        if (o >= 0 && i >= 0)
            return std::make_unique<Device> (outputName, all[outs[(size_t) o]], all[ins[(size_t) i]]);
        if (o >= 0) { auto d = std::make_unique<Device> (outputName, all[outs[(size_t) o]]); d->withInputs = false; return d; }
        if (i >= 0) { auto d = std::make_unique<Device> (inputName, all[ins[(size_t) i]]); d->withOutputs = false; return d; }
        return nullptr;
    }

private:
    std::vector<ca::Device> all;
    std::vector<size_t> ins, outs;
    Names inNames, outNames;
    bool scanned = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    std::shared_ptr<void> watch;
};
} // namespace
#endif

#if KF_LINUX
namespace
{
Names toStrings (const std::vector<std::string>& v)
{
    Names s;
    for (auto& x : v) s.push_back (String::fromUTF8 (x.c_str()));
    return s;
}

// JUCE's way of choosing channels: at least the device's least, at most its most.
int channelsToOpen (Channels chosen, int least, int most)
{
    if (chosen.getHighestBit() >= 0) for (int i = 0; chosen.countNumberOfSetBits() < least; ++i) chosen.setBit (i);
    return kf::largest (least, kf::smallest (most, chosen.getHighestBit() + 1));
}

//==============================================================================
#if KF_HAS_ALSA
class AlsaDevice final : public kf::audio::Device
{
public:
    AlsaDevice (const String& name, const String& in, const String& out)
        : kf::audio::Device (name, alsaTypeName), inputId (in), outputId (out),
          props (kf::alsa::properties (in.toStdString(), out.toStdString())) {}
    ~AlsaDevice() override { close(); }

    Names getOutputChannelNames() override { return names (props.maxOuts); }
    Names getInputChannelNames() override { return names (props.maxIns); }
    std::vector<double> getAvailableSampleRates() override { std::vector<double> a; for (double r : props.rates) a.push_back (r); return a; }
    std::vector<int> getAvailableBufferSizes() override { std::vector<int> a; for (int s : kf::alsa::bufferSizes()) a.push_back (s); return a; }
    int getDefaultBufferSize() override { return kf::alsa::defaultBufferSize; }

    String open (const Channels& inputs, const Channels& outputs, double rate, int bufferSize) override
    {
        close();
        if (bufferSize <= 0) bufferSize = getDefaultBufferSize();
        if (rate <= 0) for (double r : props.rates) if (r >= 44100) { rate = r; break; }
        if (props.rates.empty() && props.maxIns > 0 && props.maxOuts > 0) return lastError = "The input and output devices don't support a common sample rate";
        Channels ins = inputs, outs = outputs;
        if (ins.getHighestBit() >= 0) for (int i = 0; ins.countNumberOfSetBits() < (int) props.minIns; ++i) ins.setBit (i);
        for (int i = 0; outs.countNumberOfSetBits() < (int) props.minOuts; ++i) outs.setBit (i);
        const int numIns = channelsToOpen (ins, (int) props.minIns, (int) props.maxIns);
        const int numOuts = channelsToOpen (outs, (int) props.minOuts, (int) props.maxOuts);
        std::vector<int> activeIns, activeOuts;
        activeInChans.clear(); activeOutChans.clear();
        if (ins.getHighestBit() >= 0) for (int i = 0; i < numIns; ++i) if (ins[i]) { activeIns.push_back (i); activeInChans.setBit (i); }
        if (outs.getHighestBit() >= 0) for (int i = 0; i < numOuts; ++i) if (outs[i]) { activeOuts.push_back (i); activeOutChans.setBit (i); }
        const auto error = stream.open (inputId.toStdString(), outputId.toStdString(),
                                        kf::limit ((int) props.minIns, (int) props.maxIns, activeInChans.getHighestBit() + 1),
                                        kf::limit ((int) props.minOuts, (int) props.maxOuts, activeOutChans.getHighestBit() + 1),
                                        activeIns, activeOuts, rate, bufferSize);
        lastError = String::fromUTF8 (error.c_str());
        return lastError;
    }

    void close() override { stop(); stream.close(); }
    bool isOpen() override { return stream.isOpen(); }

    void start (kf::audio::DeviceCallback* cb) override
    {
        if (! stream.isOpen()) cb = nullptr;
        if (cb == callback.load()) return;
        if (cb != nullptr) cb->audioDeviceAboutToStart (this);
        auto* old = callback.exchange (cb);
        if (cb != nullptr)
            stream.start ([this] (const float* const* ins, int ni, float* const* outs, int no, int n)
            {
                if (auto* c = callback.load()) c->audioDeviceIOCallback (ins, ni, outs, no, n);
            });
        else
            stream.stop();
        if (old != nullptr && cb == nullptr) old->audioDeviceStopped();
    }
    void stop() override { start (nullptr); }

    bool isPlaying() override { return callback.load() != nullptr && lastError.isEmpty(); }
    String getLastError() override { return lastError; }
    int getCurrentBufferSizeSamples() override { return stream.bufferSize(); }
    double getCurrentSampleRate() override { return stream.rate(); }
    int getCurrentBitDepth() override { return stream.bitDepth(); }
    Channels getActiveOutputChannels() const override { return activeOutChans; }
    Channels getActiveInputChannels() const override { return activeInChans; }
    int getOutputLatencyInSamples() override { return stream.outputLatency(); }
    int getInputLatencyInSamples() override { return stream.inputLatency(); }
    int getXRunCount() const noexcept override { return stream.xruns(); }

    String inputId, outputId;

private:
    static Names names (unsigned n) { Names s; for (unsigned i = 0; i < n; ++i) s.push_back ("channel " + String ((int) i + 1)); return s; }
    kf::alsa::Properties props;
    kf::alsa::Stream stream;
    std::atomic<kf::audio::DeviceCallback*> callback { nullptr };
    Channels activeInChans, activeOutChans;
    String lastError;
};

class AlsaType final : public kf::audio::DeviceType
{
public:
    AlsaType() : kf::audio::DeviceType (alsaTypeName) {}

    void scanForDevices() override
    {
        const auto l = kf::alsa::list();
        inIds = toStrings (l.inIds); outIds = toStrings (l.outIds);
        inNames = toStrings (l.inNames); outNames = toStrings (l.outNames);
        kf::audio::numberDuplicates (inNames, true);
        kf::audio::numberDuplicates (outNames, true);
        scanned = true;
    }
    Names getDeviceNames (bool wantInputs) const override { return wantInputs ? inNames : outNames; }
    int getDefaultDeviceIndex (bool forInput) const override { return kf::largest (0, nameIndex (forInput ? inIds : outIds, "default")); }
    bool hasSeparateInputsAndOutputs() const override { return true; }
    int getIndexOfDevice (kf::audio::Device* device, bool asInput) const override
    {
        if (auto* d = dynamic_cast<AlsaDevice*> (device)) return asInput ? nameIndex (inIds, d->inputId) : nameIndex (outIds, d->outputId);
        return -1;
    }
    std::unique_ptr<kf::audio::Device> createDevice (const String& outputName, const String& inputName) override
    {
        if (! scanned) scanForDevices();
        const int i = nameIndex (inNames, inputName), o = nameIndex (outNames, outputName);
        if (i < 0 && o < 0) return nullptr;
        return std::make_unique<AlsaDevice> (o >= 0 ? outputName : inputName, at (inIds, i), at (outIds, o));
    }

private:
    Names inNames, outNames, inIds, outIds;
    bool scanned = false;
};
#endif

//==============================================================================
class JackDevice final : public kf::audio::Device
{
public:
    JackDevice (const String& in, const String& out, std::function<void()> notify)
        : kf::audio::Device (out.isEmpty() ? in : out, jackTypeName), inputName (in), outputName (out),
          client (in.toStdString(), out.toStdString()), channelsChanged (std::move (notify))
    {
        // Patched elsewhere, or the server gone: dealt with on the message thread, as JUCE's.
        client.onConnectionsChanged ([this, token = std::weak_ptr<bool> (alive)]
        {
            kf::messages::post ([this, token] { if (! token.expired()) connectionsChanged(); });
        });
        client.onShutdown ([this, token = std::weak_ptr<bool> (alive)]
        {
            kf::messages::post ([this, token]
            {
                if (token.expired()) return;
                auto* cb = callback.exchange (nullptr);
                client.stop();
                if (cb != nullptr) { cb->audioDeviceError ("JACK stopped."); cb->audioDeviceStopped(); }
            });
        });
    }
    ~JackDevice() override { alive.reset(); close(); }

    Names getOutputChannelNames() override { return toStrings (client.outputChannelNames()); }
    Names getInputChannelNames() override { return toStrings (client.inputChannelNames()); }
    std::vector<double> getAvailableSampleRates() override { std::vector<double> a; if (client.connected()) a.push_back (client.rate()); return a; }
    std::vector<int> getAvailableBufferSizes() override { std::vector<int> a; if (client.connected()) a.push_back (client.bufferSize()); return a; }
    int getDefaultBufferSize() override { return getCurrentBufferSizeSamples(); }
    int getCurrentBufferSizeSamples() override { return client.bufferSize(); }
    double getCurrentSampleRate() override { return (double) (int) client.rate(); }

    String open (const Channels& inputs, const Channels& outputs, double, int) override
    {
        if (! client.connected()) return lastError = "No JACK client running";
        lastError.clear();
        close();
        std::vector<int> ins, outs;
        for (int i = 0; i <= inputs.getHighestBit(); ++i) if (inputs[i]) ins.push_back (i);
        for (int i = 0; i <= outputs.getHighestBit(); ++i) if (outputs[i]) outs.push_back (i);
        lastError = String::fromUTF8 (client.open (ins, outs).c_str());
        return lastError;
    }
    void close() override { stop(); client.close(); }
    bool isOpen() override { return client.isOpen(); }

    void start (kf::audio::DeviceCallback* cb) override
    {
        if (! client.isOpen() || cb == callback.load()) return;
        if (cb != nullptr) cb->audioDeviceAboutToStart (this);
        auto* old = callback.exchange (cb);
        if (cb != nullptr)
            client.start ([this] (const float* const* ins, int ni, float* const* outs, int no, int n)
            {
                if (auto* c = callback.load()) c->audioDeviceIOCallback (ins, ni, outs, no, n);
            });
        else
            client.stop();
        if (old != nullptr) old->audioDeviceStopped();
    }
    void stop() override { start (nullptr); }

    bool isPlaying() override { return callback.load() != nullptr; }
    int getCurrentBitDepth() override { return 32; }
    String getLastError() override { return lastError; }
    int getXRunCount() const noexcept override { return client.xruns(); }
    Channels getActiveOutputChannels() const override { return bits (client.activeOutputs()); }
    Channels getActiveInputChannels() const override { return bits (client.activeInputs()); }
    int getOutputLatencyInSamples() override { return client.outputLatency(); }
    int getInputLatencyInSamples() override { return client.inputLatency(); }

    String inputName, outputName;

private:
    static Channels bits (const std::vector<int>& v) { Channels b; for (int i : v) b.setBit (i); return b; }

    void connectionsChanged()
    {
        if (! client.isOpen()) return;
        auto* cb = callback.load();
        if (! client.useConnected()) return;
        // As JUCE's: the callback stopped and started again with the new channels.
        if (cb != nullptr) { stop(); start (cb); }
        if (channelsChanged) channelsChanged();
    }

    kf::jack::Client client;
    std::function<void()> channelsChanged;
    std::atomic<kf::audio::DeviceCallback*> callback { nullptr };
    String lastError;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

class JackType final : public kf::audio::DeviceType
{
public:
    JackType() : kf::audio::DeviceType (jackTypeName) {}

    void scanForDevices() override
    {
        const auto l = kf::jack::list();
        inNames = toStrings (l.inputs);
        outNames = toStrings (l.outputs);
        scanned = true;
    }
    Names getDeviceNames (bool wantInputs) const override { return wantInputs ? inNames : outNames; }
    int getDefaultDeviceIndex (bool) const override { return 0; }
    bool hasSeparateInputsAndOutputs() const override { return true; }
    int getIndexOfDevice (kf::audio::Device* device, bool asInput) const override
    {
        if (auto* d = dynamic_cast<JackDevice*> (device)) return asInput ? nameIndex (inNames, d->inputName) : nameIndex (outNames, d->outputName);
        return -1;
    }
    std::unique_ptr<kf::audio::Device> createDevice (const String& outputName, const String& inputName) override
    {
        if (! scanned) scanForDevices();
        if (nameIndex (inNames, inputName) < 0 && nameIndex (outNames, outputName) < 0) return nullptr;
        return std::make_unique<JackDevice> (inputName, outputName, [this] { callDeviceChangeListeners(); });
    }

private:
    Names inNames, outNames;
    bool scanned = false;
};
} // namespace
#endif

#if KF_WINDOWS
namespace
{
namespace wa = kf::wasapi;

Names winStrings (const std::vector<std::string>& v)
{
    Names s;
    for (auto& x : v) s.push_back (String::fromUTF8 (x.c_str()));
    return s;
}

String nameOf (wa::Mode m)
{
    return m == wa::Mode::shared ? wasapiTypeName : m == wa::Mode::exclusive ? wasapiExclusiveTypeName : wasapiLowLatencyTypeName;
}

std::vector<int> indicesOf (const Channels& b)
{
    std::vector<int> v;
    for (int i = 0; i <= b.getHighestBit(); ++i) if (b[i]) v.push_back (i);
    return v;
}

class WasapiDevice final : public kf::audio::Device
{
public:
    WasapiDevice (const String& name, wa::Mode m, const String& out, const String& in)
        : kf::audio::Device (name, nameOf (m)), outputId (out), inputId (in), mode (m),
          info (wa::describe (out.toStdString(), in.toStdString(), m))
    {
        // The device gone, or its rate changed by another app: dealt with on the message
        // thread as JUCE's does (gone: closed; a new rate: opened again at it).
        stream.onEvent ([this, token = std::weak_ptr<bool> (alive)] (wa::Stream::Event e, bool byInput)
        {
            kf::messages::post ([this, token, e, byInput]
            {
                if (token.expired()) return;
                auto* cb = callback.load();
                close();
                if (e == wa::Stream::Event::gone)
                {
                    if (cb != nullptr) cb->audioDeviceError ("The audio device " + getName() + " was unplugged.");
                    return;
                }
                info = wa::describe (outputId.toStdString(), inputId.toStdString(), mode);
                const double newRate = byInput ? info.inRate : info.outRate;
                if (open (lastIns, lastOuts, newRate, stream.bufferSize()).isEmpty() && cb != nullptr) start (cb);
            });
        });
    }
    ~WasapiDevice() override { alive.reset(); close(); }

    bool ok() const { return info.ok; }

    Names getOutputChannelNames() override { Names s; for (int i = 1; i <= info.outs; ++i) s.push_back ("Output channel " + String (i)); return s; }
    Names getInputChannelNames() override { Names s; for (int i = 1; i <= info.ins; ++i) s.push_back ("Input channel " + String (i)); return s; }
    std::vector<double> getAvailableSampleRates() override { std::vector<double> a; for (double r : info.rates) a.push_back (r); return a; }
    std::vector<int> getAvailableBufferSizes() override { std::vector<int> a; for (int s : info.bufferSizes) a.push_back (s); return a; }
    int getDefaultBufferSize() override { return info.defaultBufferSize; }

    String open (const Channels& ins, const Channels& outs, double rate, int bufferSize) override
    {
        close();
        lastIns = ins;
        lastOuts = outs;
        activeIns = inputId.isNotEmpty() ? ins : Channels();
        activeOuts = outputId.isNotEmpty() ? outs : Channels();
        activeIns.setRange (info.ins, 1024, false);
        activeOuts.setRange (info.outs, 1024, false);
        lastError = String::fromUTF8 (stream.open (outputId.toStdString(), inputId.toStdString(), mode,
                                                   indicesOf (activeOuts), indicesOf (activeIns), rate, bufferSize).c_str());
        return lastError;
    }
    void close() override { stop(); stream.close(); }
    bool isOpen() override { return stream.isOpen(); }

    void start (kf::audio::DeviceCallback* cb) override
    {
        if (cb == nullptr || ! stream.isOpen() || callback.load() != nullptr) return;
        cb->audioDeviceAboutToStart (this);
        callback.store (cb);
        stream.start ([this] (const float* const* i, int ni, float* const* o, int no, int n)
        {
            if (auto* c = callback.load()) c->audioDeviceIOCallback (i, ni, o, no, n);
        });
    }
    void stop() override
    {
        stream.stop();
        if (auto* cb = callback.exchange (nullptr)) cb->audioDeviceStopped();
    }

    bool isPlaying() override { return stream.isOpen() && callback.load() != nullptr; }
    String getLastError() override { return lastError; }
    int getCurrentBufferSizeSamples() override { return stream.bufferSize(); }
    // Not opened yet, the rate Windows has it at (0229).
    double getCurrentSampleRate() override { return stream.isOpen() ? stream.rate() : info.outRate > 0 ? info.outRate : info.inRate; }
    int getCurrentBitDepth() override { return 32; }
    int getOutputLatencyInSamples() override { return stream.outputLatency(); }
    int getInputLatencyInSamples() override { return stream.inputLatency(); }
    Channels getActiveOutputChannels() const override { return activeOuts; }
    Channels getActiveInputChannels() const override { return activeIns; }
    int getXRunCount() const noexcept override { return stream.xruns(); }

    String outputId, inputId;

private:
    wa::Mode mode;
    wa::Description info;
    wa::Stream stream;
    Channels activeIns, activeOuts, lastIns, lastOuts;
    std::atomic<kf::audio::DeviceCallback*> callback { nullptr };
    String lastError;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

class WasapiType final : public kf::audio::DeviceType
{
public:
    explicit WasapiType (wa::Mode m) : kf::audio::DeviceType (nameOf (m)), mode (m)
    {
        // A device plugged in or out, or a new default: listed again and the device manager
        // told, on the message thread, if anything changed (as JUCE's).
        watch = wa::watchDevices ([this, token = std::weak_ptr<bool> (alive)]
        {
            kf::messages::post ([this, token]
            {
                if (token.expired()) return;
                const Names a = outNames, b = outIds, c = inNames, d = inIds;
                scanForDevices();
                if (a != outNames || b != outIds || c != inNames || d != inIds) callDeviceChangeListeners();
            });
        });
    }
    ~WasapiType() override { alive.reset(); watch.reset(); }

    void scanForDevices() override
    {
        const auto l = wa::list();
        outIds = winStrings (l.outIds); outNames = winStrings (l.outNames);
        inIds = winStrings (l.inIds); inNames = winStrings (l.inNames);
        kf::audio::numberDuplicates (inNames, false);
        kf::audio::numberDuplicates (outNames, false);
        scanned = true;
    }
    Names getDeviceNames (bool wantInputs) const override { return wantInputs ? inNames : outNames; }
    int getDefaultDeviceIndex (bool) const override { return 0; }
    bool hasSeparateInputsAndOutputs() const override { return true; }
    int getIndexOfDevice (kf::audio::Device* device, bool asInput) const override
    {
        if (auto* d = dynamic_cast<WasapiDevice*> (device)) return asInput ? nameIndex (inIds, d->inputId) : nameIndex (outIds, d->outputId);
        return -1;
    }
    std::unique_ptr<kf::audio::Device> createDevice (const String& outputName, const String& inputName) override
    {
        if (! scanned) scanForDevices();
        const int o = nameIndex (outNames, outputName), i = nameIndex (inNames, inputName);
        if (o < 0 && i < 0) return nullptr;
        auto d = std::make_unique<WasapiDevice> (outputName.isNotEmpty() ? outputName : inputName, mode, at (outIds, o), at (inIds, i));
        return d->ok() ? std::move (d) : nullptr;
    }

private:
    wa::Mode mode;
    Names outNames, outIds, inNames, inIds;
    bool scanned = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    std::shared_ptr<void> watch;
};
} // namespace
#endif

void simulateRateChange (kf::audio::Device& d)
{
   #if KF_MAC
    if (auto* own = dynamic_cast<Device*> (&d)) own->raw().simulate (ca::Stream::Event::rateChanged);
   #else
    kf::ignoreUnused (d);
   #endif
}

std::unique_ptr<kf::audio::DeviceType> makeType()
{
   #if KF_MAC
    return std::make_unique<Type>();
   #else
    return nullptr;
   #endif
}

std::vector<std::unique_ptr<kf::audio::DeviceType>> makeTypes()
{
    std::vector<std::unique_ptr<kf::audio::DeviceType>> types;
   #if KF_MAC
    types.push_back (std::make_unique<Type>());
   #elif KF_LINUX
    #if KF_HAS_ALSA
    types.push_back (std::make_unique<AlsaType>());
    #endif
    types.push_back (std::make_unique<JackType>());
   #elif KF_WINDOWS
    for (auto m : { kf::wasapi::Mode::shared, kf::wasapi::Mode::exclusive, kf::wasapi::Mode::lowLatency })
        types.push_back (std::make_unique<WasapiType> (m));
   #endif
    return types;
}

String ownTypeFor (const String& juceTypeName)
{
    if (juceTypeName == "CoreAudio") return typeName;
    if (juceTypeName == "ALSA") return alsaTypeName;
    if (juceTypeName == "JACK") return jackTypeName;
    if (juceTypeName == "Windows Audio") return wasapiTypeName;
    if (juceTypeName == "Windows Audio (Exclusive Mode)") return wasapiExclusiveTypeName;
    if (juceTypeName == "Windows Audio (Low Latency Mode)") return wasapiLowLatencyTypeName;
    return juceTypeName;
}

} // namespace kal::owndevices
