// Kalibre's own sound cards (kf::audio's shape, 0199 layer 7, piece 5b) seen as JUCE's
// AudioIODeviceType and AudioIODevice, for the tests that compare them with JUCE's own
// CoreAudio, ALSA, JACK and WASAPI, and drive them through JUCE's AudioDeviceManager,
// while JUCE is still there (an API move: what they check is unchanged).
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

#include "AudioDevice.h"
#include "BuiltFor.h"
#include "Text.h"

#if KF_MAC
 #include <os/workgroup.h>
// As Engine.cpp: os_workgroup_t is a pointer to OS_os_workgroup, declared by the name JUCE was built with.
struct OS_os_workgroup;
namespace juce { AudioWorkgroup makeRealAudioWorkgroup (OS_os_workgroup*); }
#endif

#include <memory>
#include <vector>

namespace kal::testing
{
inline juce::String toJ (const kf::String& s) { return juce::String::fromUTF8 (s.toStdString().c_str()); }
inline kf::String toK (const juce::String& s) { return kf::String (s.toStdString()); }

inline juce::StringArray toJ (const std::vector<kf::String>& v)
{
    juce::StringArray a;
    for (auto& s : v) a.add (toJ (s));
    return a;
}

inline juce::BigInteger toJ (const kf::audio::Channels& c)
{
    juce::BigInteger b;
    for (int i = 0; i <= c.getHighestBit(); ++i) b.setBit (i, c[i]);
    return b;
}

inline kf::audio::Channels toK (const juce::BigInteger& b)
{
    kf::audio::Channels c;
    for (int i = 0; i <= b.getHighestBit(); ++i) c.setBit (i, b[i]);
    return c;
}

class JuceOfOwnDevice final : public juce::AudioIODevice, private kf::audio::DeviceCallback
{
public:
    explicit JuceOfOwnDevice (std::unique_ptr<kf::audio::Device> d)
        : juce::AudioIODevice (toJ (d->getName()), toJ (d->getTypeName())), own (std::move (d)) {}
    ~JuceOfOwnDevice() override { own->stop(); own->close(); }

    kf::audio::Device& ownDevice() { return *own; }

    juce::StringArray getOutputChannelNames() override { return toJ (own->getOutputChannelNames()); }
    juce::StringArray getInputChannelNames() override { return toJ (own->getInputChannelNames()); }
    juce::Array<double> getAvailableSampleRates() override
    {
        juce::Array<double> a;
        for (double r : own->getAvailableSampleRates()) a.add (r);
        return a;
    }
    juce::Array<int> getAvailableBufferSizes() override
    {
        juce::Array<int> a;
        for (int s : own->getAvailableBufferSizes()) a.add (s);
        return a;
    }
    int getDefaultBufferSize() override { return own->getDefaultBufferSize(); }
    juce::String open (const juce::BigInteger& ins, const juce::BigInteger& outs, double rate, int size) override
    {
        return toJ (own->open (toK (ins), toK (outs), rate, size));
    }
    void close() override { own->close(); }
    bool isOpen() override { return own->isOpen(); }
    // The own device tells its callback it's starting and stopping (as JUCE's do, a restart at
    // a new rate too): passed on as they come.
    void start (juce::AudioIODeviceCallback* cb) override
    {
        {
            const juce::ScopedLock sl (lock);
            callback = cb;
        }
        own->start (cb != nullptr ? this : nullptr);
    }
    void stop() override
    {
        own->stop();
        const juce::ScopedLock sl (lock);
        callback = nullptr;
    }
    juce::AudioWorkgroup getWorkgroup() const override
    {
       #if KF_MAC
        auto* wg = static_cast<os_workgroup_t> (own->copyWorkgroup());
        if (wg == nullptr) return {};
        auto w = juce::makeRealAudioWorkgroup (reinterpret_cast<OS_os_workgroup*> (wg));
        os_release (wg);
        return w;
       #else
        return {};
       #endif
    }
    bool isPlaying() override { return own->isPlaying(); }
    juce::String getLastError() override { return toJ (own->getLastError()); }
    int getCurrentBufferSizeSamples() override { return own->getCurrentBufferSizeSamples(); }
    double getCurrentSampleRate() override { return own->getCurrentSampleRate(); }
    int getCurrentBitDepth() override { return own->getCurrentBitDepth(); }
    juce::BigInteger getActiveOutputChannels() const override { return toJ (own->getActiveOutputChannels()); }
    juce::BigInteger getActiveInputChannels() const override { return toJ (own->getActiveInputChannels()); }
    int getOutputLatencyInSamples() override { return own->getOutputLatencyInSamples(); }
    int getInputLatencyInSamples() override { return own->getInputLatencyInSamples(); }
    int getXRunCount() const noexcept override { return own->getXRunCount(); }

private:
    std::unique_ptr<kf::audio::Device> own;
    juce::CriticalSection lock;
    juce::AudioIODeviceCallback* callback = nullptr;

    void audioDeviceIOCallback (const float* const* ins, int numIns, float* const* outs, int numOuts, int n) override
    {
        const juce::ScopedLock sl (lock);
        if (callback != nullptr) callback->audioDeviceIOCallbackWithContext (ins, numIns, outs, numOuts, n, {});
    }
    void audioDeviceAboutToStart (kf::audio::Device*) override
    {
        const juce::ScopedLock sl (lock);
        if (callback != nullptr) callback->audioDeviceAboutToStart (this);
    }
    void audioDeviceStopped() override
    {
        const juce::ScopedLock sl (lock);
        if (callback != nullptr) callback->audioDeviceStopped();
    }
    void audioDeviceError (const kf::String& e) override
    {
        const juce::ScopedLock sl (lock);
        if (callback != nullptr) callback->audioDeviceError (toJ (e));
    }
};

class JuceOfOwnType final : public juce::AudioIODeviceType, private kf::audio::DeviceType::Listener
{
public:
    explicit JuceOfOwnType (std::unique_ptr<kf::audio::DeviceType> t)
        : juce::AudioIODeviceType (toJ (t->getTypeName())), own (std::move (t))
    {
        own->addListener (this);
    }
    ~JuceOfOwnType() override { own->removeListener (this); }

    kf::audio::DeviceType& ownType() { return *own; }

    void scanForDevices() override { own->scanForDevices(); }
    juce::StringArray getDeviceNames (bool inputs) const override { return toJ (own->getDeviceNames (inputs)); }
    int getDefaultDeviceIndex (bool inputs) const override { return own->getDefaultDeviceIndex (inputs); }
    int getIndexOfDevice (juce::AudioIODevice* d, bool inputs) const override
    {
        auto* mine = dynamic_cast<JuceOfOwnDevice*> (d);
        return mine == nullptr ? -1 : own->getIndexOfDevice (&mine->ownDevice(), inputs);
    }
    bool hasSeparateInputsAndOutputs() const override { return own->hasSeparateInputsAndOutputs(); }
    juce::AudioIODevice* createDevice (const juce::String& out, const juce::String& in) override
    {
        auto d = own->createDevice (toK (out), toK (in));
        return d == nullptr ? nullptr : new JuceOfOwnDevice (std::move (d));
    }

private:
    std::unique_ptr<kf::audio::DeviceType> own;
    void audioDeviceListChanged() override { callDeviceChangeListeners(); }
};

inline std::unique_ptr<juce::AudioIODeviceType> asJuce (std::unique_ptr<kf::audio::DeviceType> t)
{
    return t == nullptr ? nullptr : std::make_unique<JuceOfOwnType> (std::move (t));
}

inline std::vector<std::unique_ptr<juce::AudioIODeviceType>> asJuce (std::vector<std::unique_ptr<kf::audio::DeviceType>> ts)
{
    std::vector<std::unique_ptr<juce::AudioIODeviceType>> v;
    for (auto& t : ts) v.push_back (asJuce (std::move (t)));
    return v;
}

// The own device inside one of the above (for simulateRateChange).
inline kf::audio::Device& ownOf (juce::AudioIODevice& d) { return dynamic_cast<JuceOfOwnDevice&> (d).ownDevice(); }
} // namespace kal::testing
