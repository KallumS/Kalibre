/*
    kf::audio::DeviceManager - which sound card Kalibre plays through, at what
    rate and buffer size, and who hears each block (decision 0199, layer 7,
    piece 5b). docs/framework/device-manager.md explains it in full.

    JUCE's AudioDeviceManager's rules, call for call: the same choice of
    device when nothing was saved (the first kind with devices, its default
    pair that share a sample rate), the same rate and buffer size kept to the
    nearest the device has, the same channels when none were chosen, the
    same errors, the same Audio.xml (DEVICESETUP, its attributes JUCE's), the
    same order of calls to a device and to the callbacks (several summed, a
    block too long for the device cut into pieces), and the same load
    measure. Proved against JUCE's with the same made-up devices on both
    sides (Tests/App/TestOwnDeviceManager.cpp).

    Not here: MIDI. Kalibre listens to every MIDI input itself
    (Source/Engine/OwnMidi.h); the MIDI lines a saved Audio.xml has are
    kept, unread, and written back.

    No JUCE. Everything but the callbacks is for the message thread.
*/

#pragma once

#include "AudioDevice.h"
#include "Messages.h"
#include "XmlElement.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace kf::audio
{

// JUCE's AudioDeviceSetup.
struct DeviceSetup
{
    String outputDeviceName, inputDeviceName;
    double sampleRate = 0;
    int bufferSize = 0;
    Channels inputChannels;
    bool useDefaultInputChannels = true;
    Channels outputChannels;
    bool useDefaultOutputChannels = true;

    bool operator== (const DeviceSetup&) const;
    bool operator!= (const DeviceSetup& o) const { return ! operator== (o); }
};

class DeviceManager : public ChangeBroadcaster
{
public:
    DeviceManager();
    ~DeviceManager() override;

    // Opens what `savedState` (an Audio.xml's DEVICESETUP) names, or the default
    // if there's none; on failure, the default, if asked. The error, or empty.
    String initialise (int numInputChannelsNeeded, int numOutputChannelsNeeded,
                       const XmlElement* savedState, bool selectDefaultDeviceOnFailure);
    // What to keep in Audio.xml: the last choice made (none until one is).
    std::unique_ptr<XmlElement> createStateXml() const;

    DeviceSetup getAudioDeviceSetup() const { return currentSetup; }
    String setAudioDeviceSetup (const DeviceSetup&, bool treatAsChosenDevice);
    Device* getCurrentAudioDevice() const noexcept { return currentAudioDevice.get(); }
    String getCurrentAudioDeviceType() const { return currentDeviceType; }
    DeviceType* getCurrentDeviceTypeObject() const;
    void setCurrentAudioDeviceType (const String& type, bool treatAsChosenDevice);
    void closeAudioDevice();
    void restartLastAudioDevice();

    void addAudioCallback (DeviceCallback*);
    void removeAudioCallback (DeviceCallback*);
    double getCpuUsage() const { return loadMeasurer.getLoadAsProportion(); }

    // A second of 440 Hz at half level, faded in and out, added to every output (the Audio
    // tab's Test button), as JUCE's.
    void playTestSound();

    // How loud the inputs and outputs are now, smoothed, as JUCE's LevelMeter: only measured
    // while someone holds one.
    class LevelMeter
    {
    public:
        double getCurrentLevel() const noexcept { return level.load(); }
        void updateLevel (const float* const*, int numChannels, int numSamples) noexcept;
    private:
        std::atomic<float> level { 0 };
    };
    std::shared_ptr<LevelMeter> getInputLevelGetter() noexcept { return inputLevelGetter; }
    std::shared_ptr<LevelMeter> getOutputLevelGetter() noexcept { return outputLevelGetter; }
    int getXRunCount() const noexcept;

    const std::vector<std::unique_ptr<DeviceType>>& getAvailableDeviceTypes();
    void addAudioDeviceType (std::unique_ptr<DeviceType>);
    void removeAudioDeviceType (DeviceType*);

    std::recursive_mutex& getAudioCallbackLock() noexcept { return audioCallbackLock; }

    // As if a block came from the device now (tests): what the callbacks are given.
    class Handler;

private:
    std::vector<std::unique_ptr<DeviceType>> availableDeviceTypes;
    std::vector<DeviceSetup> lastDeviceTypeConfigs;
    DeviceSetup currentSetup;
    std::unique_ptr<Device> currentAudioDevice;
    std::vector<DeviceCallback*> callbacks;
    int numInputChansNeeded = 0, numOutputChansNeeded = 2;
    String currentDeviceType;
    std::unique_ptr<XmlElement> lastExplicitSettings;
    std::vector<XmlElement> midiLines;          // a saved Audio.xml's MIDIINPUT lines, kept
    String midiOutputName, midiOutputId;        // and its default MIDI output
    bool listNeedsScanning = true;
    std::vector<std::vector<float>> tempBuffer;
    std::vector<float*> tempChans;
    std::recursive_mutex audioCallbackLock;
    LoadMeasurer loadMeasurer;
    std::vector<float> testSound;
    int testSoundPosition = 0;
    std::shared_ptr<LevelMeter> inputLevelGetter = std::make_shared<LevelMeter>(), outputLevelGetter = std::make_shared<LevelMeter>();
    std::unique_ptr<Handler> handler;

    friend class Handler;
    void audioDeviceIOCallbackInt (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples);
    void audioDeviceAboutToStartInt (Device*);
    void audioDeviceStoppedInt();
    void audioDeviceListChanged();

    void stopDevice();
    void updateXml();
    void updateCurrentSetup();
    void createDeviceTypesIfNeeded();
    void scanDevicesIfNeeded();
    void deleteCurrentDevice();
    void insertDefaultDeviceNames (DeviceSetup&) const;
    String initialiseDefault (const DeviceSetup* preferredSetupOptions);
    String initialiseFromXML (const XmlElement&, bool selectDefaultDeviceOnFailure, const DeviceSetup* preferredSetupOptions);
    DeviceType* findType (const String& inputName, const String& outputName);
    DeviceType* findType (const String& typeName);
    void pickCurrentDeviceTypeWithDevices();
};

} // namespace kf::audio
