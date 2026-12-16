// kf::audio::DeviceManager: JUCE's AudioDeviceManager's rules, in the same
// order, so the same devices answer the same way (docs/framework/device-manager.md).

#include "DeviceManager.h"
#include "Clock.h"
#include "Threads.h"

#include <cmath>
#include <cstring>
#include <map>
#include <thread>

namespace kf::audio
{

//==============================================================================
void Channels::trim()
{
    while (! bits.empty() && ! bits.back()) bits.pop_back();
}

void Channels::setBit (int bit, bool on)
{
    if (bit < 0) return;
    if (on)
    {
        if (bit >= (int) bits.size()) bits.resize ((size_t) bit + 1, false);
        bits[(size_t) bit] = true;
    }
    else if (bit < (int) bits.size())
    {
        bits[(size_t) bit] = false;
        trim();
    }
}

void Channels::setRange (int start, int count, bool on)
{
    if (start < 0) { count += start; start = 0; }
    if (count <= 0) return;
    if (on)
    {
        if (start + count > (int) bits.size()) bits.resize ((size_t) (start + count), false);
        for (int i = start; i < start + count; ++i) bits[(size_t) i] = true;
    }
    else
    {
        for (int i = start; i < std::min (start + count, (int) bits.size()); ++i) bits[(size_t) i] = false;
        trim();
    }
}

String Channels::toString2() const
{
    if (bits.empty()) return "0";
    std::string s;
    for (size_t i = bits.size(); i-- > 0;) s += bits[i] ? '1' : '0';
    return String (std::move (s));
}

Channels Channels::parse2 (const String& text)
{
    // As BigInteger::parseString: each 0 or 1 shifts the rest up, anything else is skipped.
    std::vector<bool> msbFirst;
    for (char c : text.toStdString())
        if (c == '0' || c == '1') msbFirst.push_back (c == '1');
    Channels ch;
    ch.bits.assign (msbFirst.rbegin(), msbFirst.rend());
    ch.trim();
    return ch;
}

void numberDuplicates (std::vector<String>& names, bool appendNumberToFirstInstance)
{
    const auto from = [&] (const String& s, size_t start) -> long
    {
        for (size_t i = start; i < names.size(); ++i) if (names[i] == s) return (long) i;
        return -1;
    };
    for (size_t i = 0; i + 1 < names.size(); ++i)
    {
        auto next = from (names[i], i + 1);
        if (next < 0) continue;
        const auto original = names[i];
        int number = 0;
        if (appendNumberToFirstInstance) names[i] = original + " (" + String (++number) + ")";
        else ++number;
        while (next >= 0)
        {
            names[(size_t) next] = names[(size_t) next] + " (" + String (++number) + ")";
            next = from (original, (size_t) next + 1);
        }
    }
}

//==============================================================================
void LoadMeasurer::reset (double sampleRate, int blockSize)
{
    bool expected = false;
    while (! busy.compare_exchange_weak (expected, true, std::memory_order_acquire)) { expected = false; std::this_thread::yield(); }
    cpu = 0;
    xruns = 0;
    samplesPerBlock = blockSize;
    msPerSample = (sampleRate > 0.0 && blockSize > 0) ? 1000.0 / sampleRate : 0;
    busy.store (false, std::memory_order_release);
}

void LoadMeasurer::registerRenderTime (double milliseconds, int numSamples)
{
    bool expected = false;
    if (! busy.compare_exchange_strong (expected, true, std::memory_order_acquire)) return;   // only tried, as JUCE's
    if (msPerSample != 0.0)
    {
        const auto maxMilliseconds = numSamples * msPerSample;
        const auto used = milliseconds / maxMilliseconds;
        const auto proportion = cpu.load();
        cpu = proportion + 0.2 * (used - proportion);
        if (milliseconds > maxMilliseconds) ++xruns;
    }
    busy.store (false, std::memory_order_release);
}

double LoadMeasurer::getLoadAsProportion() const
{
    return std::clamp (cpu.load(), 0.0, 1.0);
}

LoadMeasurer::ScopedTimer::ScopedTimer (LoadMeasurer& m, int numSamples)
    : owner (m), start (time::msCounterHiRes()), samples (numSamples) {}

LoadMeasurer::ScopedTimer::~ScopedTimer()
{
    owner.registerRenderTime (time::msCounterHiRes() - start, samples);
}

//==============================================================================
bool DeviceSetup::operator== (const DeviceSetup& o) const
{
    return outputDeviceName == o.outputDeviceName && inputDeviceName == o.inputDeviceName
        && sampleRate == o.sampleRate && bufferSize == o.bufferSize
        && inputChannels == o.inputChannels && useDefaultInputChannels == o.useDefaultInputChannels
        && outputChannels == o.outputChannels && useDefaultOutputChannels == o.useDefaultOutputChannels;
}

namespace
{
template <typename T>
T findNearestValue (const std::vector<T>& values, T target)
{
    if (values.empty()) return {};
    const auto it = std::lower_bound (values.begin(), values.end(), target);
    if (it == values.begin()) return *it;
    if (it == values.end()) return *(it - 1);
    const auto upper = *it, lower = *(it - 1);
    return std::abs (target - lower) < std::abs (target - upper) ? lower : upper;
}

bool deviceListContains (DeviceType* type, bool isInput, const String& name)
{
    for (auto& deviceName : type->getDeviceNames (isInput))
        if (deviceName.trim().equalsIgnoreCase (name.trim()))
            return true;
    return false;
}

bool listHas (const std::vector<String>& v, const String& s) { return std::find (v.begin(), v.end(), s) != v.end(); }

// As JUCE's StringArray::move (from, to): an index out of range does nothing.
void moveTo (std::vector<String>& v, int from, int to)
{
    if (from < 0 || from >= (int) v.size() || from == to) return;
    auto s = v[(size_t) from];
    v.erase (v.begin() + from);
    v.insert (v.begin() + std::min (to, (int) v.size()), s);
}
} // namespace

//==============================================================================
// JUCE's CallbackMaxSizeEnforcer and CallbackHandler in one: no block longer than the
// device said it would give, then on to the manager.
class DeviceManager::Handler final : public DeviceCallback, public DeviceType::Listener
{
public:
    explicit Handler (DeviceManager& m) : owner (m) {}

    void audioDeviceAboutToStart (Device* device) override
    {
        maximumSize = device->getCurrentBufferSizeSamples();
        storedIns.resize ((size_t) device->getActiveInputChannels().countNumberOfSetBits());
        storedOuts.resize ((size_t) device->getActiveOutputChannels().countNumberOfSetBits());
        owner.audioDeviceAboutToStartInt (device);
    }

    void audioDeviceIOCallback (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples) override
    {
        if (maximumSize <= 0)   // JACK can say 0 while it changes
        {
            for (int i = 0; i < numOuts; ++i)
                if (auto* c = outs[i]) std::memset (c, 0, (size_t) numSamples * sizeof (float));
            return;
        }
        numIns = std::min (numIns, (int) storedIns.size());
        numOuts = std::min (numOuts, (int) storedOuts.size());
        for (int position = 0; position < numSamples;)
        {
            const auto length = std::min (maximumSize, numSamples - position);
            for (int i = 0; i < numIns; ++i) storedIns[(size_t) i] = ins[i] + position;
            for (int i = 0; i < numOuts; ++i) storedOuts[(size_t) i] = outs[i] + position;
            owner.audioDeviceIOCallbackInt (storedIns.data(), numIns, storedOuts.data(), numOuts, length);
            position += length;
        }
    }

    void audioDeviceStopped() override { owner.audioDeviceStoppedInt(); }
    // Not passed on: JUCE's CallbackMaxSizeEnforcer, in front of its manager, doesn't, so a
    // device's error never reached a callback there (the step "an error from the device").
    void audioDeviceError (const String&) override {}
    void audioDeviceListChanged() override { owner.audioDeviceListChanged(); }

private:
    DeviceManager& owner;
    std::vector<const float*> storedIns;
    std::vector<float*> storedOuts;
    int maximumSize = 0;
};

//==============================================================================
DeviceManager::DeviceManager() : handler (std::make_unique<Handler> (*this)) {}

DeviceManager::~DeviceManager()
{
    currentAudioDevice.reset();
    for (auto& t : availableDeviceTypes) t->removeListener (handler.get());
}

void DeviceManager::createDeviceTypesIfNeeded()
{
    // JUCE makes its own kinds here when none were given; Kalibre always gives its own.
    if (availableDeviceTypes.empty()) return;
}

void DeviceManager::pickCurrentDeviceTypeWithDevices()
{
    const auto hasDevices = [] (const DeviceType* t) { return ! t->getDeviceNames (true).empty() || ! t->getDeviceNames (false).empty(); };
    if (auto* type = findType (currentDeviceType))
        if (hasDevices (type)) return;
    for (auto& t : availableDeviceTypes)
        if (hasDevices (t.get())) { currentDeviceType = t->getTypeName(); return; }
}

const std::vector<std::unique_ptr<DeviceType>>& DeviceManager::getAvailableDeviceTypes()
{
    scanDevicesIfNeeded();
    return availableDeviceTypes;
}

void DeviceManager::updateCurrentSetup()
{
    if (currentAudioDevice != nullptr)
    {
        currentSetup.sampleRate = currentAudioDevice->getCurrentSampleRate();
        currentSetup.bufferSize = currentAudioDevice->getCurrentBufferSizeSamples();
        currentSetup.inputChannels = currentAudioDevice->getActiveInputChannels();
        currentSetup.outputChannels = currentAudioDevice->getActiveOutputChannels();
    }
}

void DeviceManager::audioDeviceListChanged()
{
    if (currentAudioDevice != nullptr)
    {
        const auto stillThere = [&]
        {
            const auto typeName = currentAudioDevice->getTypeName();
            const auto deviceName = currentAudioDevice->getName();
            for (auto& t : availableDeviceTypes)
                if (typeName == t->getTypeName())
                    if (listHas (t->getDeviceNames (true), deviceName) || listHas (t->getDeviceNames (false), deviceName))
                        return true;
            return false;
        }();
        if (! stillThere)
        {
            closeAudioDevice();
            const auto setup = currentSetup;
            if (auto e = createStateXml()) initialiseFromXML (*e, true, &setup);
            else initialiseDefault (&setup);
        }
        updateCurrentSetup();
    }
    sendChangeMessage();
}

void DeviceManager::addAudioDeviceType (std::unique_ptr<DeviceType> type)
{
    if (type == nullptr) return;
    availableDeviceTypes.push_back (std::move (type));
    lastDeviceTypeConfigs.emplace_back();
    availableDeviceTypes.back()->addListener (handler.get());
}

void DeviceManager::removeAudioDeviceType (DeviceType* type)
{
    for (size_t i = 0; i < availableDeviceTypes.size(); ++i)
        if (availableDeviceTypes[i].get() == type)
        {
            type->removeListener (handler.get());
            availableDeviceTypes.erase (availableDeviceTypes.begin() + (long) i);
            lastDeviceTypeConfigs.erase (lastDeviceTypeConfigs.begin() + (long) i);
            return;
        }
}

//==============================================================================
String DeviceManager::initialise (int numInputChannelsNeeded, int numOutputChannelsNeeded,
                                  const XmlElement* xml, bool selectDefaultDeviceOnFailure)
{
    scanDevicesIfNeeded();
    pickCurrentDeviceTypeWithDevices();
    numInputChansNeeded = numInputChannelsNeeded;
    numOutputChansNeeded = numOutputChannelsNeeded;
    if (xml != nullptr && xml->hasTagName ("DEVICESETUP"))
        return initialiseFromXML (*xml, selectDefaultDeviceOnFailure, nullptr);
    return initialiseDefault (nullptr);
}

String DeviceManager::initialiseDefault (const DeviceSetup* preferredSetupOptions)
{
    DeviceSetup setup;
    if (preferredSetupOptions != nullptr) setup = *preferredSetupOptions;
    insertDefaultDeviceNames (setup);
    return setAudioDeviceSetup (setup, false);
}

String DeviceManager::initialiseFromXML (const XmlElement& xml, bool selectDefaultDeviceOnFailure, const DeviceSetup* preferredSetupOptions)
{
    lastExplicitSettings = std::make_unique<XmlElement> (xml);

    DeviceSetup setup;
    if (preferredSetupOptions != nullptr) setup = *preferredSetupOptions;

    if (xml.getStringAttribute ("audioDeviceName").isNotEmpty())
        setup.inputDeviceName = setup.outputDeviceName = xml.getStringAttribute ("audioDeviceName");
    else
    {
        setup.inputDeviceName = xml.getStringAttribute ("audioInputDeviceName");
        setup.outputDeviceName = xml.getStringAttribute ("audioOutputDeviceName");
    }

    currentDeviceType = xml.getStringAttribute ("deviceType");
    if (findType (currentDeviceType) == nullptr)
    {
        if (auto* type = findType (setup.inputDeviceName, setup.outputDeviceName))
            currentDeviceType = type->getTypeName();
        else if (! availableDeviceTypes.empty())
            currentDeviceType = availableDeviceTypes.front()->getTypeName();
    }

    setup.bufferSize = xml.getIntAttribute ("audioDeviceBufferSize", setup.bufferSize);
    setup.sampleRate = xml.getDoubleAttribute ("audioDeviceRate", setup.sampleRate);
    setup.inputChannels = Channels::parse2 (xml.getStringAttribute ("audioDeviceInChans", "11"));
    setup.outputChannels = Channels::parse2 (xml.getStringAttribute ("audioDeviceOutChans", "11"));
    setup.useDefaultInputChannels = ! xml.hasAttribute ("audioDeviceInChans");
    setup.useDefaultOutputChannels = ! xml.hasAttribute ("audioDeviceOutChans");

    // Kept as they were, for a Kalibre that reads them (JUCE's MIDI lines).
    midiLines.clear();
    for (auto* c : xml.getChildWithTagNameIterator ("MIDIINPUT")) midiLines.push_back (*c);
    midiOutputName = xml.getStringAttribute ("defaultMidiOutput");
    midiOutputId = xml.getStringAttribute ("defaultMidiOutputDevice");

    auto error = setAudioDeviceSetup (setup, true);
    if (error.isNotEmpty() && selectDefaultDeviceOnFailure)
        error = initialise (numInputChansNeeded, numOutputChansNeeded, nullptr, false);
    return error;
}

void DeviceManager::insertDefaultDeviceNames (DeviceSetup& setup) const
{
    auto* type = getCurrentDeviceTypeObject();
    if (type == nullptr) return;

    enum class Direction { out, in };
    // A pair that share a sample rate, if there is one: JUCE's way.
    const auto devicesToTest = [&] (Direction dir)
    {
        const auto isInput = dir == Direction::in;
        const auto& name = isInput ? setup.inputDeviceName : setup.outputDeviceName;
        if (! name.isEmpty()) return std::vector<String> { name };
        const auto needed = isInput ? numInputChansNeeded : numOutputChansNeeded;
        auto names = needed > 0 ? type->getDeviceNames (isInput) : std::vector<String>();
        moveTo (names, type->getDefaultDeviceIndex (isInput), 0);
        return names;
    };

    std::map<std::pair<Direction, std::string>, std::vector<double>> ratesCache;
    const auto supportedRates = [&] (Direction dir, const String& deviceName) -> const std::vector<double>&
    {
        const auto key = std::make_pair (dir, deviceName.toStdString());
        if (auto it = ratesCache.find (key); it != ratesCache.end()) return it->second;
        auto& entry = ratesCache[key];
        if (auto temp = type->createDevice (dir == Direction::in ? String() : deviceName, dir == Direction::in ? deviceName : String()))
            entry = temp->getAvailableSampleRates();
        return entry;
    };
    const auto validate = [&] (const String& out, const String& in)
    {
        const auto& outRates = supportedRates (Direction::out, out);
        const auto& inRates = supportedRates (Direction::in, in);
        return std::any_of (inRates.begin(), inRates.end(), [&] (double r) { return std::find (outRates.begin(), outRates.end(), r) != outRates.end(); });
    };

    const auto outputsToTest = devicesToTest (Direction::out);
    const auto inputsToTest = devicesToTest (Direction::in);
    if (setup.outputDeviceName.isEmpty() && ! outputsToTest.empty()) setup.outputDeviceName = outputsToTest[0];
    if (setup.inputDeviceName.isEmpty() && ! inputsToTest.empty()) setup.inputDeviceName = inputsToTest[0];
    if (outputsToTest.size() < 2 && inputsToTest.size() < 2) return;

    for (const auto& out : outputsToTest)
        for (const auto& in : inputsToTest)
            if (validate (out, in))
            {
                setup.outputDeviceName = out;
                setup.inputDeviceName = in;
                return;
            }
}

std::unique_ptr<XmlElement> DeviceManager::createStateXml() const
{
    if (lastExplicitSettings != nullptr) return std::make_unique<XmlElement> (*lastExplicitSettings);
    return {};
}

//==============================================================================
void DeviceManager::scanDevicesIfNeeded()
{
    if (listNeedsScanning)
    {
        listNeedsScanning = false;
        createDeviceTypesIfNeeded();
        for (auto& t : availableDeviceTypes) t->scanForDevices();
    }
}

DeviceType* DeviceManager::findType (const String& typeName)
{
    scanDevicesIfNeeded();
    for (auto& t : availableDeviceTypes)
        if (t->getTypeName() == typeName) return t.get();
    return nullptr;
}

DeviceType* DeviceManager::findType (const String& inputName, const String& outputName)
{
    scanDevicesIfNeeded();
    for (auto& t : availableDeviceTypes)
        if ((inputName.isNotEmpty() && deviceListContains (t.get(), true, inputName))
            || (outputName.isNotEmpty() && deviceListContains (t.get(), false, outputName)))
            return t.get();
    return nullptr;
}

void DeviceManager::deleteCurrentDevice()
{
    currentAudioDevice.reset();
    currentSetup.inputDeviceName = {};
    currentSetup.outputDeviceName = {};
}

void DeviceManager::setCurrentAudioDeviceType (const String& type, bool treatAsChosenDevice)
{
    for (size_t i = 0; i < availableDeviceTypes.size(); ++i)
    {
        if (availableDeviceTypes[i]->getTypeName() == type && currentDeviceType != type)
        {
            if (currentAudioDevice != nullptr)
            {
                closeAudioDevice();
                Thread::sleep (1500);   // as JUCE: a moment for the system's devices to settle
            }
            currentDeviceType = type;
            auto s = lastDeviceTypeConfigs[i];
            insertDefaultDeviceNames (s);
            setAudioDeviceSetup (s, treatAsChosenDevice);
            sendChangeMessage();
            break;
        }
    }
}

DeviceType* DeviceManager::getCurrentDeviceTypeObject() const
{
    for (auto& t : availableDeviceTypes)
        if (t->getTypeName() == currentDeviceType) return t.get();
    return availableDeviceTypes.empty() ? nullptr : availableDeviceTypes.front().get();
}

namespace
{
void updateSetupChannels (DeviceSetup& setup, int defaultNumIns, int defaultNumOuts)
{
    const auto update = [] (const String& deviceName, Channels& channels, int defaultNum)
    {
        if (deviceName.isEmpty()) channels.clear();
        else if (defaultNum != -1)
        {
            channels.clear();
            channels.setRange (0, defaultNum, true);
        }
    };
    update (setup.inputDeviceName, setup.inputChannels, setup.useDefaultInputChannels ? defaultNumIns : -1);
    update (setup.outputDeviceName, setup.outputChannels, setup.useDefaultOutputChannels ? defaultNumOuts : -1);
}
} // namespace

String DeviceManager::setAudioDeviceSetup (const DeviceSetup& newSetup, bool treatAsChosenDevice)
{
    if (newSetup != currentSetup) sendChangeMessage();
    else if (currentAudioDevice != nullptr) return {};

    stopDevice();

    if (getCurrentDeviceTypeObject() == nullptr || (newSetup.inputDeviceName.isEmpty() && newSetup.outputDeviceName.isEmpty()))
    {
        deleteCurrentDevice();
        if (treatAsChosenDevice) updateXml();
        return {};
    }

    String error;
    const auto needsNewDevice = currentSetup.inputDeviceName != newSetup.inputDeviceName
                             || currentSetup.outputDeviceName != newSetup.outputDeviceName
                             || currentAudioDevice == nullptr;
    if (needsNewDevice)
    {
        deleteCurrentDevice();
        scanDevicesIfNeeded();
        auto* type = getCurrentDeviceTypeObject();
        for (const auto isInput : { false, true })
        {
            const auto& name = isInput ? newSetup.inputDeviceName : newSetup.outputDeviceName;
            if (name.isNotEmpty() && ! deviceListContains (type, isInput, name))
                return "No such device: " + name;
        }
        currentAudioDevice = type->createDevice (newSetup.outputDeviceName, newSetup.inputDeviceName);
        if (currentAudioDevice == nullptr)
            error = "Can't open the audio device!\n\n"
                    "This may be because another application is currently using the same device - "
                    "if so, you should close any other applications and try again!";
        else
            error = currentAudioDevice->getLastError();
        if (error.isNotEmpty())
        {
            deleteCurrentDevice();
            return error;
        }
    }

    currentSetup = newSetup;
    if (! currentSetup.useDefaultInputChannels) numInputChansNeeded = currentSetup.inputChannels.countNumberOfSetBits();
    if (! currentSetup.useDefaultOutputChannels) numOutputChansNeeded = currentSetup.outputChannels.countNumberOfSetBits();
    updateSetupChannels (currentSetup, numInputChansNeeded, numOutputChansNeeded);

    if (currentSetup.inputChannels.isZero() && currentSetup.outputChannels.isZero())
    {
        if (treatAsChosenDevice) updateXml();
        return {};
    }

    const auto currentRate = currentAudioDevice->getCurrentSampleRate();
    currentSetup.sampleRate = findNearestValue (currentAudioDevice->getAvailableSampleRates(),
                                                currentSetup.sampleRate != 0 ? currentSetup.sampleRate : (currentRate > 0.0 ? currentRate : 44100.0));
    const auto requestedBufferSize = currentSetup.bufferSize != 0 ? currentSetup.bufferSize : currentAudioDevice->getDefaultBufferSize();
    const auto preBufferSize = findNearestValue (currentAudioDevice->getAvailableBufferSizes(), requestedBufferSize);

    error = currentAudioDevice->open (currentSetup.inputChannels, currentSetup.outputChannels, currentSetup.sampleRate, preBufferSize);
    if (error.isEmpty())
    {
        // A new rate can change the sizes the device has.
        currentSetup.bufferSize = findNearestValue (currentAudioDevice->getAvailableBufferSizes(), requestedBufferSize);
        if (preBufferSize != currentSetup.bufferSize)
            error = currentAudioDevice->open (currentSetup.inputChannels, currentSetup.outputChannels, currentSetup.sampleRate, currentSetup.bufferSize);
    }
    if (error.isEmpty())
    {
        currentDeviceType = currentAudioDevice->getTypeName();
        currentAudioDevice->start (handler.get());
        error = currentAudioDevice->getLastError();
    }
    if (error.isEmpty())
    {
        updateCurrentSetup();
        for (size_t i = 0; i < availableDeviceTypes.size(); ++i)
            if (availableDeviceTypes[i]->getTypeName() == currentDeviceType)
                lastDeviceTypeConfigs[i] = currentSetup;
        if (treatAsChosenDevice) updateXml();
    }
    else
        deleteCurrentDevice();
    return error;
}

void DeviceManager::stopDevice()
{
    if (currentAudioDevice != nullptr) currentAudioDevice->stop();
    std::vector<float> old;
    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    std::swap (old, testSound);
}

void DeviceManager::playTestSound()
{
    {
        std::vector<float> old;   // let go of outside the lock
        {
            const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
            std::swap (old, testSound);
        }
    }
    testSoundPosition = 0;
    if (currentAudioDevice == nullptr) return;

    const auto sampleRate = currentAudioDevice->getCurrentSampleRate();
    const auto length = (int) sampleRate;
    const double phasePerSample = 6.283185307179586476925286766559 / (sampleRate / 440.0);
    std::vector<float> sound ((size_t) length);
    for (int i = 0; i < length; ++i) sound[(size_t) i] = 0.5f * (float) std::sin (i * phasePerSample);
    // JUCE's applyGainRamp, twice: in over the first tenth, out over the last quarter.
    const auto ramp = [&] (int start, int n, float gain, float end)
    {
        const auto increment = (end - gain) / (float) n;
        for (int i = start; i < start + n; ++i) { sound[(size_t) i] *= gain; gain += increment; }
    };
    ramp (0, length / 10, 0.0f, 1.0f);
    ramp (length - length / 4, length / 4, 1.0f, 0.0f);

    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    std::swap (testSound, sound);
}

void DeviceManager::LevelMeter::updateLevel (const float* const* channelData, int numChannels, int numSamples) noexcept
{
    auto localLevel = level.load();
    if (numChannels > 0)
    {
        for (int j = 0; j < numSamples; ++j)
        {
            float s = 0;
            for (int i = 0; i < numChannels; ++i) s += std::abs (channelData[i][j]);
            s /= (float) numChannels;
            if (s > localLevel) localLevel = s;
            else if (localLevel > 0.001f) localLevel *= 0.99992f;
            else localLevel = 0;
        }
    }
    else
        localLevel = 0;
    level = localLevel;
}

void DeviceManager::closeAudioDevice()
{
    stopDevice();
    currentAudioDevice.reset();
    loadMeasurer.reset();
}

void DeviceManager::restartLastAudioDevice()
{
    if (currentAudioDevice == nullptr)
    {
        if (currentSetup.inputDeviceName.isEmpty() && currentSetup.outputDeviceName.isEmpty()) return;   // none opened yet
        const auto s = currentSetup;
        setAudioDeviceSetup (s, false);
    }
}

void DeviceManager::updateXml()
{
    lastExplicitSettings = std::make_unique<XmlElement> ("DEVICESETUP");
    lastExplicitSettings->setAttribute ("deviceType", currentDeviceType);
    lastExplicitSettings->setAttribute ("audioOutputDeviceName", currentSetup.outputDeviceName);
    lastExplicitSettings->setAttribute ("audioInputDeviceName", currentSetup.inputDeviceName);
    if (currentAudioDevice != nullptr)
    {
        lastExplicitSettings->setAttribute ("audioDeviceRate", currentAudioDevice->getCurrentSampleRate());
        lastExplicitSettings->setAttribute ("audioDeviceBufferSize", currentAudioDevice->getCurrentBufferSizeSamples());
        if (! currentSetup.useDefaultInputChannels)
            lastExplicitSettings->setAttribute ("audioDeviceInChans", currentSetup.inputChannels.toString2());
        if (! currentSetup.useDefaultOutputChannels)
            lastExplicitSettings->setAttribute ("audioDeviceOutChans", currentSetup.outputChannels.toString2());
    }
    for (auto& m : midiLines) lastExplicitSettings->addChildElement (new XmlElement (m));
    if (midiOutputName.isNotEmpty() || midiOutputId.isNotEmpty())
    {
        lastExplicitSettings->setAttribute ("defaultMidiOutput", midiOutputName);
        lastExplicitSettings->setAttribute ("defaultMidiOutputDevice", midiOutputId);
    }
}

//==============================================================================
void DeviceManager::addAudioCallback (DeviceCallback* newCallback)
{
    {
        const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
        if (std::find (callbacks.begin(), callbacks.end(), newCallback) != callbacks.end()) return;
    }
    if (currentAudioDevice != nullptr && newCallback != nullptr)
        newCallback->audioDeviceAboutToStart (currentAudioDevice.get());
    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    callbacks.push_back (newCallback);
}

void DeviceManager::removeAudioCallback (DeviceCallback* callbackToRemove)
{
    if (callbackToRemove == nullptr) return;
    bool needsDeinitialising = currentAudioDevice != nullptr;
    {
        const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
        const auto it = std::find (callbacks.begin(), callbacks.end(), callbackToRemove);
        needsDeinitialising = needsDeinitialising && it != callbacks.end();
        if (it != callbacks.end()) callbacks.erase (it);
    }
    if (needsDeinitialising) callbackToRemove->audioDeviceStopped();
}

void DeviceManager::audioDeviceIOCallbackInt (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples)
{
    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    if (inputLevelGetter.use_count() > 1) inputLevelGetter->updateLevel (ins, numIns, numSamples);   // only while watched, as JUCE's
    if (! callbacks.empty())
    {
        LoadMeasurer::ScopedTimer timer (loadMeasurer, numSamples);
        callbacks[0]->audioDeviceIOCallback (ins, numIns, outs, numOuts, numSamples);
        if (callbacks.size() > 1)
        {
            // The rest into a buffer of their own, added to the first's (made ready when the device
            // started; grown here only if a block is longer than it said).
            const auto chans = (size_t) std::max (1, numOuts);
            if (tempBuffer.size() < chans) tempBuffer.resize (chans);
            tempChans.resize (tempBuffer.size());
            for (size_t c = 0; c < tempBuffer.size(); ++c)
            {
                if ((int) tempBuffer[c].size() < std::max (1, numSamples)) tempBuffer[c].resize ((size_t) std::max (1, numSamples));
                tempChans[c] = tempBuffer[c].data();
            }
            for (size_t i = callbacks.size(); --i > 0;)
            {
                callbacks[i]->audioDeviceIOCallback (ins, numIns, tempChans.data(), numOuts, numSamples);
                for (int chan = 0; chan < numOuts; ++chan)
                    if (auto* src = tempChans[(size_t) chan])
                        if (auto* dst = outs[chan])
                            for (int j = 0; j < numSamples; ++j) dst[j] += src[j];
            }
        }
    }
    else
        for (int i = 0; i < numOuts; ++i) std::memset (outs[i], 0, (size_t) numSamples * sizeof (float));

    if (! testSound.empty())
    {
        const auto n = std::min (numSamples, (int) testSound.size() - testSoundPosition);
        const auto* src = testSound.data() + testSoundPosition;
        for (int i = 0; i < numOuts; ++i)
            if (auto* dst = outs[i])
                for (int j = 0; j < n; ++j) dst[j] += src[j];
        testSoundPosition += n;
        if (testSoundPosition >= (int) testSound.size()) testSound.clear();   // kept, not let go of, on the audio thread
    }
    if (outputLevelGetter.use_count() > 1) outputLevelGetter->updateLevel (outs, numOuts, numSamples);
}

void DeviceManager::audioDeviceAboutToStartInt (Device* device)
{
    loadMeasurer.reset (device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples());
    updateCurrentSetup();
    {
        const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
        const auto chans = (size_t) std::max (1, device->getActiveOutputChannels().countNumberOfSetBits());
        const auto size = (size_t) std::max (1, device->getCurrentBufferSizeSamples());
        tempBuffer.assign (chans, std::vector<float> (size));
        tempChans.assign (chans, nullptr);
        for (size_t i = callbacks.size(); i-- > 0;) callbacks[i]->audioDeviceAboutToStart (device);
    }
    sendChangeMessage();
}

void DeviceManager::audioDeviceStoppedInt()
{
    sendChangeMessage();
    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    loadMeasurer.reset();
    for (size_t i = callbacks.size(); i-- > 0;) callbacks[i]->audioDeviceStopped();
}

int DeviceManager::getXRunCount() const noexcept
{
    const auto deviceXRuns = currentAudioDevice != nullptr ? currentAudioDevice->getXRunCount() : -1;
    return std::max (0, deviceXRuns) + loadMeasurer.getXRunCount();
}

} // namespace kf::audio
