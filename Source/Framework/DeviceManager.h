/*
    kf::audio::DeviceManager - which sound card Kalibre plays through, at what
    rate and buffer size, and who hears each block (decision 0199, layer 7,
    piece 5b; written again for Kalibre, 0201). docs/framework/device-manager.md
    explains it in full.

    With nothing saved it picks the first kind that has devices and its
    default output, with an input that can run at the same rate; it keeps the
    rate and buffer size to the nearest the card has, turns on as many
    channels as were asked for when none were chosen, writes the choice to
    Audio.xml (DEVICESETUP, the attributes every Kalibre has written), calls
    the callbacks for each block (several summed, a block longer than the card
    said it would give cut into pieces) and measures their load. Each step,
    call for call, is held to the answers kept in Tests/App/References, with
    made-up cards (Tests/App/TestOwnDeviceManager.cpp).

    Not here: MIDI. Kalibre listens to every MIDI input itself
    (Source/Engine/OwnMidi.h); the MIDI lines a saved Audio.xml has are
    kept, unread, and written back.

    Everything but the callbacks is for the message thread.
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

// A choice of card: its names, rate, buffer size and channels (0 for "the card's own").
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

    // `first`: played before the others, whenever it was added (the engine, whose place in the song they go by).
    void addAudioCallback (DeviceCallback*, bool first = false);
    void removeAudioCallback (DeviceCallback*);
    double getCpuUsage() const { return loadMeasurer.getLoadAsProportion(); }

    // A second of 440 Hz at half level, faded in over its first tenth and out over its
    // last quarter, added to every output (the Audio tab's Test button).
    void playTestSound();

    // How loud the inputs and outputs are now: each sample's level across the channels,
    // held at peaks and let fall slowly. Only measured while someone holds one.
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

private:
    // Between the card and the manager: each block, cut to the size the card said.
    class Feed;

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
    std::unique_ptr<Feed> feed;

    friend class Feed;
    void playBlock (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples);
    void deviceStarting (Device*);
    void deviceStopped();
    void deviceListChanged();

    String openCard (const DeviceSetup&);
    void chooseChannels();
    String startCard();
    void stopDevice();
    void updateXml();
    void updateCurrentSetup();
    void scanDevicesIfNeeded();
    void deleteCurrentDevice();
    void insertDefaultDeviceNames (DeviceSetup&) const;
    String initialiseDefault (const DeviceSetup* startingFrom);
    String initialiseFromXML (const XmlElement&, bool selectDefaultDeviceOnFailure, const DeviceSetup* startingFrom);
    DeviceType* findType (const String& inputName, const String& outputName);
    DeviceType* findType (const String& typeName);
    void pickCurrentDeviceTypeWithDevices();
};

} // namespace kf::audio
