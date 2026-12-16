/*
    kf::audio's sound cards, as one shape: a kind of device (CoreAudio,
    ALSA, JACK, Windows Audio), a device of that kind, and what it calls for
    each block (decision 0199, layer 7, piece 5b). docs/framework/device-manager.md
    explains it with the device manager that keeps them.

    The calls are JUCE's AudioIODeviceType, AudioIODevice and
    AudioIODeviceCallback, under the same names, so Kalibre's own devices
    (kf::coreaudio, kf::alsa, kf::jack, kf::wasapi, given this shape in
    Source/Engine/OwnAudioDevice.cpp) are kept by kf::audio::DeviceManager as
    JUCE's device manager kept them. `Channels` is the part of JUCE's
    BigInteger the devices used: which channels are on, written as JUCE
    writes them in Audio.xml ("1011").

    No JUCE. Listing, opening and closing are for the message thread; a
    device calls its callback on its own real-time thread.
*/

#pragma once

#include "Text.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace kf::audio
{

// Which channels are on: JUCE's BigInteger as the devices used it.
class Channels
{
public:
    Channels() = default;

    bool operator[] (int bit) const noexcept { return bit >= 0 && bit < (int) bits.size() && bits[(size_t) bit]; }
    void setBit (int bit, bool on = true);
    void setRange (int start, int count, bool on);
    void clear() noexcept { bits.clear(); }
    bool isZero() const noexcept { return bits.empty(); }
    int countNumberOfSetBits() const noexcept { return (int) std::count (bits.begin(), bits.end(), true); }
    int getHighestBit() const noexcept { return (int) bits.size() - 1; }   // -1 if none

    // As JUCE's toString (2) and parseString (text, 2): the highest channel first,
    // "0" when none; reading skips anything not a 0 or 1.
    String toString2() const;
    static Channels parse2 (const String&);

    bool operator== (const Channels& o) const noexcept { return bits == o.bits; }
    bool operator!= (const Channels& o) const noexcept { return bits != o.bits; }

private:
    std::vector<bool> bits;   // no trailing offs, so two with the same channels are equal
    void trim();
};

class Device;

// StringArray::appendNumbersToDuplicates (case kept): two cards with one name told
// apart, " (1)", " (2)", the first numbered too if asked.
void numberDuplicates (std::vector<String>& names, bool appendNumberToFirstInstance);

// What a device calls (JUCE's AudioIODeviceCallback): each block on its own thread,
// and when it starts, stops or fails.
class DeviceCallback
{
public:
    virtual ~DeviceCallback() = default;
    virtual void audioDeviceIOCallback (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples) = 0;
    virtual void audioDeviceAboutToStart (Device*) = 0;
    virtual void audioDeviceStopped() = 0;
    virtual void audioDeviceError (const String&) {}
};

// One sound card (or a pair, outputs on one and inputs on another), as JUCE's AudioIODevice.
class Device
{
public:
    Device (const String& deviceName, const String& deviceTypeName) : name (deviceName), typeName (deviceTypeName) {}
    virtual ~Device() = default;
    Device (const Device&) = delete;
    Device& operator= (const Device&) = delete;

    const String& getName() const noexcept { return name; }
    const String& getTypeName() const noexcept { return typeName; }

    virtual std::vector<String> getOutputChannelNames() = 0;
    virtual std::vector<String> getInputChannelNames() = 0;
    virtual std::vector<double> getAvailableSampleRates() = 0;
    virtual std::vector<int> getAvailableBufferSizes() = 0;
    virtual int getDefaultBufferSize() = 0;

    virtual String open (const Channels& inputs, const Channels& outputs, double sampleRate, int bufferSize) = 0;
    virtual void close() = 0;
    virtual bool isOpen() = 0;
    virtual void start (DeviceCallback*) = 0;
    virtual void stop() = 0;
    virtual bool isPlaying() = 0;
    virtual String getLastError() = 0;

    virtual int getCurrentBufferSizeSamples() = 0;
    virtual double getCurrentSampleRate() = 0;
    virtual int getCurrentBitDepth() = 0;
    virtual Channels getActiveOutputChannels() const = 0;
    virtual Channels getActiveInputChannels() const = 0;
    virtual int getOutputLatencyInSamples() = 0;
    virtual int getInputLatencyInSamples() = 0;
    virtual int getXRunCount() const noexcept { return -1; }
    // The Mac's audio workgroup (an os_workgroup_t, retained: os_release it), or nullptr.
    virtual void* copyWorkgroup() const { return nullptr; }

protected:
    String name, typeName;
};

// A kind of device, and the devices of that kind (JUCE's AudioIODeviceType).
class DeviceType
{
public:
    explicit DeviceType (const String& name) : typeName (name) {}
    virtual ~DeviceType() = default;
    DeviceType (const DeviceType&) = delete;
    DeviceType& operator= (const DeviceType&) = delete;

    const String& getTypeName() const noexcept { return typeName; }

    virtual void scanForDevices() = 0;
    virtual std::vector<String> getDeviceNames (bool wantInputNames = false) const = 0;
    virtual int getDefaultDeviceIndex (bool forInput) const = 0;
    virtual int getIndexOfDevice (Device*, bool asInput) const = 0;
    virtual bool hasSeparateInputsAndOutputs() const = 0;
    virtual std::unique_ptr<Device> createDevice (const String& outputDeviceName, const String& inputDeviceName) = 0;

    // Told on the message thread when the list of devices changes.
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void audioDeviceListChanged() = 0;
    };
    void addListener (Listener* l) { if (std::find (listeners.begin(), listeners.end(), l) == listeners.end()) listeners.push_back (l); }
    void removeListener (Listener* l) { listeners.erase (std::remove (listeners.begin(), listeners.end(), l), listeners.end()); }

protected:
    void callDeviceChangeListeners() { for (auto* l : std::vector<Listener*> (listeners)) l->audioDeviceListChanged(); }

private:
    String typeName;
    std::vector<Listener*> listeners;
};

// How much of each block's time the callbacks took, smoothed (JUCE's AudioProcessLoadMeasurer).
// The audio thread's calls only try the lock: they never wait.
class LoadMeasurer
{
public:
    void reset (double sampleRate = 0, int blockSize = 0);
    void registerRenderTime (double milliseconds, int numSamples);
    double getLoadAsProportion() const;
    int getXRunCount() const { return xruns.load(); }

    // Times one block, from here to the end of the scope.
    class ScopedTimer
    {
    public:
        ScopedTimer (LoadMeasurer&, int numSamples);
        ~ScopedTimer();
    private:
        LoadMeasurer& owner;
        double start;
        int samples;
    };

private:
    std::atomic<bool> busy { false };
    std::atomic<double> cpu { 0 };
    std::atomic<int> xruns { 0 };
    double msPerSample = 0;
    int samplesPerBlock = 0;
};

} // namespace kf::audio
