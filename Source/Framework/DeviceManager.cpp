// kf::audio::DeviceManager: which card, at what rate and size, and who hears each block
// (docs/framework/device-manager.md). Each step asks the cards the same things in the same
// order as every Kalibre has, so a card answers the same way.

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
// Channels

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
        return;
    }
    if (bit < (int) bits.size()) bits[(size_t) bit] = false;
    trim();
}

void Channels::setRange (int start, int count, bool on)
{
    const int end = start + count;
    start = std::max (start, 0);
    if (end <= start) return;
    if (on && end > (int) bits.size()) bits.resize ((size_t) end, false);
    for (int i = start; i < std::min (end, (int) bits.size()); ++i) bits[(size_t) i] = on;
    trim();
}

String Channels::toString2() const
{
    if (bits.empty()) return "0";
    std::string said;
    for (auto it = bits.rbegin(); it != bits.rend(); ++it) said += *it ? '1' : '0';
    return String (std::move (said));
}

Channels Channels::parse2 (const String& text)
{
    Channels channels;
    for (char c : text.toStdString())   // each digit read pushes those before it up a channel
        if (c == '0' || c == '1') channels.bits.insert (channels.bits.begin(), c == '1');
    channels.trim();
    return channels;
}

void numberDuplicates (std::vector<String>& names, bool appendNumberToFirstInstance)
{
    for (size_t i = 0; i + 1 < names.size(); ++i)
    {
        const String name = names[i];
        std::vector<size_t> later;
        for (size_t j = i + 1; j < names.size(); ++j)
            if (names[j] == name) later.push_back (j);
        if (later.empty()) continue;

        int number = 1;
        if (appendNumberToFirstInstance) names[i] = name + " (1)";
        for (auto j : later) names[j] = name + " (" + String (++number) + ")";
    }
}

//==============================================================================
// LoadMeasurer

void LoadMeasurer::reset (double sampleRate, int blockSize)
{
    for (bool expected = false; ! busy.compare_exchange_weak (expected, true, std::memory_order_acquire); expected = false)
        std::this_thread::yield();
    cpu = 0;
    xruns = 0;
    samplesPerBlock = blockSize;
    msPerSample = sampleRate > 0.0 && blockSize > 0 ? 1000.0 / sampleRate : 0;
    busy.store (false, std::memory_order_release);
}

// Each block's share of its own time, the meter moving a fifth of the way to it; a block
// that took longer than it lasts counted as a dropout. Skipped while reset holds it.
void LoadMeasurer::registerRenderTime (double milliseconds, int numSamples)
{
    bool expected = false;
    if (! busy.compare_exchange_strong (expected, true, std::memory_order_acquire)) return;
    if (msPerSample != 0.0)
    {
        const auto lasts = numSamples * msPerSample;
        const auto was = cpu.load();
        cpu = was + 0.2 * (milliseconds / lasts - was);
        if (milliseconds > lasts) ++xruns;
    }
    busy.store (false, std::memory_order_release);
}

double LoadMeasurer::getLoadAsProportion() const { return std::clamp (cpu.load(), 0.0, 1.0); }

LoadMeasurer::ScopedTimer::ScopedTimer (LoadMeasurer& m, int numSamples)
    : owner (m), start (time::msCounterHiRes()), samples (numSamples) {}

LoadMeasurer::ScopedTimer::~ScopedTimer() { owner.registerRenderTime (time::msCounterHiRes() - start, samples); }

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
// The value in a list (lowest first) nearest the one wanted, the higher of two as near.
template <typename T>
T nearest (const std::vector<T>& sorted, T wanted)
{
    if (sorted.empty()) return {};
    const auto above = std::lower_bound (sorted.begin(), sorted.end(), wanted);
    if (above == sorted.begin()) return *above;
    if (above == sorted.end()) return sorted.back();
    const auto below = *(above - 1);
    return std::abs (wanted - below) < std::abs (wanted - *above) ? below : *above;
}

// Whether a kind lists a card of this name, ignoring case and spaces at either end.
bool kindHas (DeviceType* type, bool isInput, const String& name)
{
    const auto list = type->getDeviceNames (isInput);
    return std::any_of (list.begin(), list.end(), [&] (const String& n) { return n.trim().equalsIgnoreCase (name.trim()); });
}

bool listsName (const std::vector<String>& list, const String& s) { return std::find (list.begin(), list.end(), s) != list.end(); }

// The name at `from` moved to the front; nothing for a place that isn't in the list.
void toFront (std::vector<String>& list, int from)
{
    if (from <= 0 || from >= (int) list.size()) return;
    std::rotate (list.begin(), list.begin() + from, list.begin() + from + 1);
}

// Where a choice uses the card's own channels: the first `count` on (a count of -1 leaves
// them), or none for no card.
void defaultChannels (const String& card, Channels& channels, bool useDefault, int count)
{
    if (card.isEmpty()) channels.clear();
    else if (useDefault && count != -1)
    {
        channels.clear();
        channels.setRange (0, count, true);
    }
}
} // namespace

//==============================================================================
// Between a card and the manager: no block longer than the card said it would give (a
// longer one is played in pieces), and none at all while it says 0 (JACK, changing).
// A card's errors stop here, as they always have: no callback is told of them.
class DeviceManager::Feed final : public DeviceCallback, public DeviceType::Listener
{
public:
    explicit Feed (DeviceManager& m) : owner (m) {}

    void audioDeviceAboutToStart (Device* device) override
    {
        longest = device->getCurrentBufferSizeSamples();
        pieceIns.resize ((size_t) device->getActiveInputChannels().countNumberOfSetBits());
        pieceOuts.resize ((size_t) device->getActiveOutputChannels().countNumberOfSetBits());
        owner.deviceStarting (device);
    }

    void audioDeviceIOCallback (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples) override
    {
        if (longest <= 0)
        {
            for (int c = 0; c < numOuts; ++c)
                if (outs[c] != nullptr) std::memset (outs[c], 0, (size_t) numSamples * sizeof (float));
            return;
        }
        numIns = std::min (numIns, (int) pieceIns.size());
        numOuts = std::min (numOuts, (int) pieceOuts.size());
        for (int at = 0; at < numSamples;)
        {
            const auto length = std::min (longest, numSamples - at);
            for (int c = 0; c < numIns; ++c) pieceIns[(size_t) c] = ins[c] + at;
            for (int c = 0; c < numOuts; ++c) pieceOuts[(size_t) c] = outs[c] + at;
            owner.playBlock (pieceIns.data(), numIns, pieceOuts.data(), numOuts, length);
            at += length;
        }
    }

    void audioDeviceStopped() override { owner.deviceStopped(); }
    void audioDeviceError (const String&) override {}
    void audioDeviceListChanged() override { owner.deviceListChanged(); }

private:
    DeviceManager& owner;
    std::vector<const float*> pieceIns;
    std::vector<float*> pieceOuts;
    int longest = 0;
};

//==============================================================================
DeviceManager::DeviceManager() : feed (std::make_unique<Feed> (*this)) {}

DeviceManager::~DeviceManager()
{
    currentAudioDevice.reset();
    for (auto& t : availableDeviceTypes) t->removeListener (feed.get());
}

void DeviceManager::addAudioDeviceType (std::unique_ptr<DeviceType> type)
{
    if (type == nullptr) return;
    availableDeviceTypes.push_back (std::move (type));
    lastDeviceTypeConfigs.emplace_back();
    availableDeviceTypes.back()->addListener (feed.get());
}

void DeviceManager::removeAudioDeviceType (DeviceType* type)
{
    const auto it = std::find_if (availableDeviceTypes.begin(), availableDeviceTypes.end(), [type] (const auto& t) { return t.get() == type; });
    if (it == availableDeviceTypes.end()) return;
    type->removeListener (feed.get());
    lastDeviceTypeConfigs.erase (lastDeviceTypeConfigs.begin() + (it - availableDeviceTypes.begin()));
    availableDeviceTypes.erase (it);
}

const std::vector<std::unique_ptr<DeviceType>>& DeviceManager::getAvailableDeviceTypes()
{
    scanDevicesIfNeeded();
    return availableDeviceTypes;
}

void DeviceManager::scanDevicesIfNeeded()
{
    if (! listNeedsScanning) return;
    listNeedsScanning = false;
    for (auto& t : availableDeviceTypes) t->scanForDevices();
}

DeviceType* DeviceManager::findType (const String& typeName)
{
    scanDevicesIfNeeded();
    for (auto& t : availableDeviceTypes)
        if (t->getTypeName() == typeName) return t.get();
    return nullptr;
}

// The first kind that lists either card.
DeviceType* DeviceManager::findType (const String& inputName, const String& outputName)
{
    scanDevicesIfNeeded();
    for (auto& t : availableDeviceTypes)
        if ((inputName.isNotEmpty() && kindHas (t.get(), true, inputName))
            || (outputName.isNotEmpty() && kindHas (t.get(), false, outputName)))
            return t.get();
    return nullptr;
}

// The kind chosen, or the first there is.
DeviceType* DeviceManager::getCurrentDeviceTypeObject() const
{
    for (auto& t : availableDeviceTypes)
        if (t->getTypeName() == currentDeviceType) return t.get();
    return availableDeviceTypes.empty() ? nullptr : availableDeviceTypes.front().get();
}

// The kind chosen if it has cards (inputs asked first), otherwise the first that has.
void DeviceManager::pickCurrentDeviceTypeWithDevices()
{
    const auto hasCards = [] (const DeviceType* t) { return ! t->getDeviceNames (true).empty() || ! t->getDeviceNames (false).empty(); };
    if (auto* chosen = findType (currentDeviceType); chosen != nullptr && hasCards (chosen)) return;
    for (auto& t : availableDeviceTypes)
        if (hasCards (t.get()))
        {
            currentDeviceType = t->getTypeName();
            return;
        }
}

void DeviceManager::updateCurrentSetup()
{
    if (currentAudioDevice == nullptr) return;
    currentSetup.sampleRate = currentAudioDevice->getCurrentSampleRate();
    currentSetup.bufferSize = currentAudioDevice->getCurrentBufferSizeSamples();
    currentSetup.inputChannels = currentAudioDevice->getActiveInputChannels();
    currentSetup.outputChannels = currentAudioDevice->getActiveOutputChannels();
}

// A card unplugged: the saved choice tried again (the default where it fails), or the
// default with the setup as it was.
void DeviceManager::deviceListChanged()
{
    if (currentAudioDevice != nullptr)
    {
        const auto kind = currentAudioDevice->getTypeName();
        const auto card = currentAudioDevice->getName();
        bool stillThere = false;
        for (auto& t : availableDeviceTypes)
            if (t->getTypeName() == kind && (listsName (t->getDeviceNames (true), card) || listsName (t->getDeviceNames (false), card)))
            {
                stillThere = true;
                break;
            }
        if (! stillThere)
        {
            closeAudioDevice();
            const auto was = currentSetup;
            if (auto saved = createStateXml()) initialiseFromXML (*saved, true, &was);
            else initialiseDefault (&was);
        }
        updateCurrentSetup();
    }
    sendChangeMessage();
}

//==============================================================================
// Starting

String DeviceManager::initialise (int numInputChannelsNeeded, int numOutputChannelsNeeded,
                                  const XmlElement* saved, bool selectDefaultDeviceOnFailure)
{
    scanDevicesIfNeeded();
    pickCurrentDeviceTypeWithDevices();
    numInputChansNeeded = numInputChannelsNeeded;
    numOutputChansNeeded = numOutputChannelsNeeded;
    if (saved != nullptr && saved->hasTagName ("DEVICESETUP"))
        return initialiseFromXML (*saved, selectDefaultDeviceOnFailure, nullptr);
    return initialiseDefault (nullptr);
}

String DeviceManager::initialiseDefault (const DeviceSetup* startingFrom)
{
    auto setup = startingFrom != nullptr ? *startingFrom : DeviceSetup();
    insertDefaultDeviceNames (setup);
    return setAudioDeviceSetup (setup, false);
}

// Audio.xml's choice: its cards (one name for both, or one each), its kind (where it has
// none Kalibre knows, the kind that lists the cards, or the first), its rate and size, and
// its channels ("11" where it names none, then the card's own).
String DeviceManager::initialiseFromXML (const XmlElement& xml, bool selectDefaultDeviceOnFailure, const DeviceSetup* startingFrom)
{
    lastExplicitSettings = std::make_unique<XmlElement> (xml);
    auto setup = startingFrom != nullptr ? *startingFrom : DeviceSetup();

    const auto both = xml.getStringAttribute ("audioDeviceName");
    setup.inputDeviceName = both.isNotEmpty() ? both : xml.getStringAttribute ("audioInputDeviceName");
    setup.outputDeviceName = both.isNotEmpty() ? both : xml.getStringAttribute ("audioOutputDeviceName");

    currentDeviceType = xml.getStringAttribute ("deviceType");
    if (findType (currentDeviceType) == nullptr)
    {
        if (auto* type = findType (setup.inputDeviceName, setup.outputDeviceName)) currentDeviceType = type->getTypeName();
        else if (! availableDeviceTypes.empty()) currentDeviceType = availableDeviceTypes.front()->getTypeName();
    }

    setup.bufferSize = xml.getIntAttribute ("audioDeviceBufferSize", setup.bufferSize);
    setup.sampleRate = xml.getDoubleAttribute ("audioDeviceRate", setup.sampleRate);
    setup.inputChannels = Channels::parse2 (xml.getStringAttribute ("audioDeviceInChans", "11"));
    setup.outputChannels = Channels::parse2 (xml.getStringAttribute ("audioDeviceOutChans", "11"));
    setup.useDefaultInputChannels = ! xml.hasAttribute ("audioDeviceInChans");
    setup.useDefaultOutputChannels = ! xml.hasAttribute ("audioDeviceOutChans");

    midiLines.clear();   // kept as they were, and written back
    for (auto* line : xml.getChildWithTagNameIterator ("MIDIINPUT")) midiLines.push_back (*line);
    midiOutputName = xml.getStringAttribute ("defaultMidiOutput");
    midiOutputId = xml.getStringAttribute ("defaultMidiOutputDevice");

    auto error = setAudioDeviceSetup (setup, true);
    if (error.isNotEmpty() && selectDefaultDeviceOnFailure)
        error = initialise (numInputChansNeeded, numOutputChansNeeded, nullptr, false);
    return error;
}

// The cards a choice leaves unnamed: the kind's default first (outputs, then inputs, each
// only where channels are needed), and where either side has several, the first pair that
// share a sample rate. Each card's rates asked once.
void DeviceManager::insertDefaultDeviceNames (DeviceSetup& setup) const
{
    auto* type = getCurrentDeviceTypeObject();
    if (type == nullptr) return;

    const auto candidates = [&] (bool isInput)
    {
        const auto& named = isInput ? setup.inputDeviceName : setup.outputDeviceName;
        if (named.isNotEmpty()) return std::vector<String> { named };
        auto names = (isInput ? numInputChansNeeded : numOutputChansNeeded) > 0 ? type->getDeviceNames (isInput) : std::vector<String>();
        toFront (names, type->getDefaultDeviceIndex (isInput));
        return names;
    };
    const auto outs = candidates (false);
    const auto ins = candidates (true);
    if (setup.outputDeviceName.isEmpty() && ! outs.empty()) setup.outputDeviceName = outs.front();
    if (setup.inputDeviceName.isEmpty() && ! ins.empty()) setup.inputDeviceName = ins.front();
    if (outs.size() < 2 && ins.size() < 2) return;

    std::map<std::pair<bool, std::string>, std::vector<double>> asked;
    const auto ratesOf = [&] (bool isInput, const String& card) -> const std::vector<double>&
    {
        const auto key = std::make_pair (isInput, card.toStdString());
        if (const auto found = asked.find (key); found != asked.end()) return found->second;
        auto& rates = asked[key];
        if (auto device = isInput ? type->createDevice ({}, card) : type->createDevice (card, {}))
            rates = device->getAvailableSampleRates();
        return rates;
    };
    for (const auto& out : outs)
        for (const auto& in : ins)
        {
            const auto& outRates = ratesOf (false, out);
            const auto& inRates = ratesOf (true, in);
            if (std::any_of (inRates.begin(), inRates.end(), [&] (double r) { return std::find (outRates.begin(), outRates.end(), r) != outRates.end(); }))
            {
                setup.outputDeviceName = out;
                setup.inputDeviceName = in;
                return;
            }
        }
}

std::unique_ptr<XmlElement> DeviceManager::createStateXml() const
{
    return lastExplicitSettings != nullptr ? std::make_unique<XmlElement> (*lastExplicitSettings) : nullptr;
}

//==============================================================================
// Choosing

void DeviceManager::deleteCurrentDevice()
{
    currentAudioDevice.reset();
    currentSetup.inputDeviceName = {};
    currentSetup.outputDeviceName = {};
}

void DeviceManager::setCurrentAudioDeviceType (const String& type, bool treatAsChosenDevice)
{
    if (type == currentDeviceType) return;
    for (size_t i = 0; i < availableDeviceTypes.size(); ++i)
        if (availableDeviceTypes[i]->getTypeName() == type)
        {
            if (currentAudioDevice != nullptr)
            {
                closeAudioDevice();
                Thread::sleep (1500);   // a moment for the system's cards to settle
            }
            currentDeviceType = type;
            auto setup = lastDeviceTypeConfigs[i];   // as this kind was left
            insertDefaultDeviceNames (setup);
            setAudioDeviceSetup (setup, treatAsChosenDevice);
            sendChangeMessage();
            return;
        }
}

String DeviceManager::setAudioDeviceSetup (const DeviceSetup& wanted, bool treatAsChosenDevice)
{
    if (wanted != currentSetup) sendChangeMessage();
    else if (currentAudioDevice != nullptr) return {};   // already so

    stopDevice();

    const bool noCard = wanted.inputDeviceName.isEmpty() && wanted.outputDeviceName.isEmpty();
    if (getCurrentDeviceTypeObject() == nullptr || noCard)
    {
        deleteCurrentDevice();
        if (treatAsChosenDevice) updateXml();
        return {};
    }

    const bool sameCards = currentAudioDevice != nullptr
                        && currentSetup.inputDeviceName == wanted.inputDeviceName
                        && currentSetup.outputDeviceName == wanted.outputDeviceName;
    if (! sameCards)
        if (const auto error = openCard (wanted); error.isNotEmpty()) return error;

    currentSetup = wanted;
    chooseChannels();
    if (currentSetup.inputChannels.isZero() && currentSetup.outputChannels.isZero())
    {
        if (treatAsChosenDevice) updateXml();
        return {};
    }

    const auto error = startCard();
    if (error.isNotEmpty())
    {
        deleteCurrentDevice();
        return error;
    }
    updateCurrentSetup();
    for (size_t i = 0; i < availableDeviceTypes.size(); ++i)
        if (availableDeviceTypes[i]->getTypeName() == currentDeviceType)
            lastDeviceTypeConfigs[i] = currentSetup;
    if (treatAsChosenDevice) updateXml();
    return {};
}

// The cards made afresh, each checked first (the output, then the input); the error, or
// empty.
String DeviceManager::openCard (const DeviceSetup& wanted)
{
    deleteCurrentDevice();
    scanDevicesIfNeeded();
    auto* type = getCurrentDeviceTypeObject();
    if (wanted.outputDeviceName.isNotEmpty() && ! kindHas (type, false, wanted.outputDeviceName))
        return "No such device: " + wanted.outputDeviceName;
    if (wanted.inputDeviceName.isNotEmpty() && ! kindHas (type, true, wanted.inputDeviceName))
        return "No such device: " + wanted.inputDeviceName;

    currentAudioDevice = type->createDevice (wanted.outputDeviceName, wanted.inputDeviceName);
    const auto error = currentAudioDevice == nullptr
                     ? String ("Can't open the audio device!\n\n"
                               "This may be because another application is currently using the same device - "
                               "if so, you should close any other applications and try again!")
                     : currentAudioDevice->getLastError();
    if (error.isNotEmpty()) deleteCurrentDevice();
    return error;
}

// A choice's own channels count as what's needed from now on; where it uses the card's
// own, that many are turned on.
void DeviceManager::chooseChannels()
{
    if (! currentSetup.useDefaultInputChannels) numInputChansNeeded = currentSetup.inputChannels.countNumberOfSetBits();
    if (! currentSetup.useDefaultOutputChannels) numOutputChansNeeded = currentSetup.outputChannels.countNumberOfSetBits();
    defaultChannels (currentSetup.inputDeviceName, currentSetup.inputChannels, currentSetup.useDefaultInputChannels, numInputChansNeeded);
    defaultChannels (currentSetup.outputDeviceName, currentSetup.outputChannels, currentSetup.useDefaultOutputChannels, numOutputChansNeeded);
}

// The card opened at the rate nearest the one asked (or its own, or 44.1 kHz) and the size
// nearest the one asked (or its own), opened again where the rate changed the sizes it has,
// then started. The error, or empty.
String DeviceManager::startCard()
{
    auto& card = *currentAudioDevice;
    const auto cardsRate = card.getCurrentSampleRate();
    const auto rateAsked = currentSetup.sampleRate != 0 ? currentSetup.sampleRate : (cardsRate > 0.0 ? cardsRate : 44100.0);
    currentSetup.sampleRate = nearest (card.getAvailableSampleRates(), rateAsked);
    const auto sizeAsked = currentSetup.bufferSize != 0 ? currentSetup.bufferSize : card.getDefaultBufferSize();
    const auto firstSize = nearest (card.getAvailableBufferSizes(), sizeAsked);

    auto error = card.open (currentSetup.inputChannels, currentSetup.outputChannels, currentSetup.sampleRate, firstSize);
    if (error.isNotEmpty()) return error;
    currentSetup.bufferSize = nearest (card.getAvailableBufferSizes(), sizeAsked);
    if (currentSetup.bufferSize != firstSize)
    {
        error = card.open (currentSetup.inputChannels, currentSetup.outputChannels, currentSetup.sampleRate, currentSetup.bufferSize);
        if (error.isNotEmpty()) return error;
    }
    currentDeviceType = card.getTypeName();
    card.start (feed.get());
    return card.getLastError();
}

// The card stopped and the test sound let go of (outside the callbacks' lock).
void DeviceManager::stopDevice()
{
    if (currentAudioDevice != nullptr) currentAudioDevice->stop();
    std::vector<float> old;
    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    std::swap (old, testSound);
}

void DeviceManager::closeAudioDevice()
{
    stopDevice();
    currentAudioDevice.reset();
    loadMeasurer.reset();
}

// The card last chosen opened again, if it was closed (and one ever was opened).
void DeviceManager::restartLastAudioDevice()
{
    if (currentAudioDevice != nullptr) return;
    if (currentSetup.inputDeviceName.isEmpty() && currentSetup.outputDeviceName.isEmpty()) return;
    const auto setup = currentSetup;
    setAudioDeviceSetup (setup, false);
}

// What Audio.xml keeps: the kind and cards; with a card, its rate and size, and channels
// where they were chosen; the MIDI lines it was read with.
void DeviceManager::updateXml()
{
    auto xml = std::make_unique<XmlElement> ("DEVICESETUP");
    xml->setAttribute ("deviceType", currentDeviceType);
    xml->setAttribute ("audioOutputDeviceName", currentSetup.outputDeviceName);
    xml->setAttribute ("audioInputDeviceName", currentSetup.inputDeviceName);
    if (currentAudioDevice != nullptr)
    {
        xml->setAttribute ("audioDeviceRate", currentAudioDevice->getCurrentSampleRate());
        xml->setAttribute ("audioDeviceBufferSize", currentAudioDevice->getCurrentBufferSizeSamples());
        if (! currentSetup.useDefaultInputChannels) xml->setAttribute ("audioDeviceInChans", currentSetup.inputChannels.toString2());
        if (! currentSetup.useDefaultOutputChannels) xml->setAttribute ("audioDeviceOutChans", currentSetup.outputChannels.toString2());
    }
    for (auto& line : midiLines) xml->addChildElement (new XmlElement (line));
    if (midiOutputName.isNotEmpty() || midiOutputId.isNotEmpty())
    {
        xml->setAttribute ("defaultMidiOutput", midiOutputName);
        xml->setAttribute ("defaultMidiOutputDevice", midiOutputId);
    }
    lastExplicitSettings = std::move (xml);
}

//==============================================================================
// The test sound and levels

void DeviceManager::playTestSound()
{
    {
        std::vector<float> old;   // let go of outside the lock
        const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
        std::swap (old, testSound);
    }
    testSoundPosition = 0;
    if (currentAudioDevice == nullptr) return;

    const auto rate = currentAudioDevice->getCurrentSampleRate();
    const auto length = (int) rate;
    const double step = 6.283185307179586476925286766559 / (rate / 440.0);
    std::vector<float> sound ((size_t) length);
    for (int i = 0; i < length; ++i) sound[(size_t) i] = 0.5f * (float) std::sin (i * step);

    // A gain from `from` to `to` over n samples, each sample's a step on from the last's.
    const auto fade = [&] (int start, int n, float from, float to)
    {
        const auto by = (to - from) / (float) n;
        for (int i = start; i < start + n; ++i, from += by) sound[(size_t) i] *= from;
    };
    fade (0, length / 10, 0.0f, 1.0f);
    fade (length - length / 4, length / 4, 1.0f, 0.0f);

    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    std::swap (testSound, sound);
}

void DeviceManager::LevelMeter::updateLevel (const float* const* channels, int numChannels, int numSamples) noexcept
{
    if (numChannels <= 0)
    {
        level = 0;
        return;
    }
    auto now = level.load();
    for (int j = 0; j < numSamples; ++j)
    {
        float sum = 0;
        for (int c = 0; c < numChannels; ++c) sum += std::abs (channels[c][j]);
        const float mean = sum / (float) numChannels;
        if (mean > now) now = mean;
        else if (now > 0.001f) now *= 0.99992f;
        else now = 0;
    }
    level = now;
}

int DeviceManager::getXRunCount() const noexcept
{
    const auto cards = currentAudioDevice != nullptr ? currentAudioDevice->getXRunCount() : -1;
    return std::max (0, cards) + loadMeasurer.getXRunCount();
}

//==============================================================================
// The callbacks

void DeviceManager::addAudioCallback (DeviceCallback* callback, bool first)
{
    {
        const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
        if (std::find (callbacks.begin(), callbacks.end(), callback) != callbacks.end()) return;
    }
    if (currentAudioDevice != nullptr && callback != nullptr) callback->audioDeviceAboutToStart (currentAudioDevice.get());
    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    callbacks.insert (first ? callbacks.begin() : callbacks.end(), callback);
}

void DeviceManager::removeAudioCallback (DeviceCallback* callback)
{
    if (callback == nullptr) return;
    const bool hadCard = currentAudioDevice != nullptr;
    bool wasThere = false;
    {
        const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
        if (const auto it = std::find (callbacks.begin(), callbacks.end(), callback); it != callbacks.end())
        {
            callbacks.erase (it);
            wasThere = true;
        }
    }
    if (wasThere && hadCard) callback->audioDeviceStopped();
}

// One block: the first callback writes the outputs; each of the rest, last first, into
// buffers of its own added to them. Then the test sound added, and the levels measured.
void DeviceManager::playBlock (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples)
{
    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    if (inputLevelGetter.use_count() > 1) inputLevelGetter->updateLevel (ins, numIns, numSamples);

    if (callbacks.empty())
    {
        for (int c = 0; c < numOuts; ++c)
            if (outs[c] != nullptr) std::memset (outs[c], 0, (size_t) numSamples * sizeof (float));
    }
    else
    {
        LoadMeasurer::ScopedTimer timer (loadMeasurer, numSamples);
        callbacks.front()->audioDeviceIOCallback (ins, numIns, outs, numOuts, numSamples);
        if (callbacks.size() > 1)
        {
            // Made ready when the card started; grown here only for a block longer than it said.
            const auto channels = (size_t) std::max (1, numOuts);
            const auto length = (size_t) std::max (1, numSamples);
            if (tempBuffer.size() < channels) tempBuffer.resize (channels);
            tempChans.resize (tempBuffer.size());
            for (size_t c = 0; c < tempBuffer.size(); ++c)
            {
                if (tempBuffer[c].size() < length) tempBuffer[c].resize (length);
                tempChans[c] = tempBuffer[c].data();
            }
            for (size_t i = callbacks.size(); --i > 0;)
            {
                callbacks[i]->audioDeviceIOCallback (ins, numIns, tempChans.data(), numOuts, numSamples);
                for (int c = 0; c < numOuts; ++c)
                    if (auto* to = outs[c])
                        for (int j = 0; j < numSamples; ++j) to[j] += tempChans[(size_t) c][j];
            }
        }
    }

    if (! testSound.empty())
    {
        const auto n = std::min (numSamples, (int) testSound.size() - testSoundPosition);
        const auto* from = testSound.data() + testSoundPosition;
        for (int c = 0; c < numOuts; ++c)
            if (auto* to = outs[c])
                for (int j = 0; j < n; ++j) to[j] += from[j];
        testSoundPosition += n;
        if (testSoundPosition >= (int) testSound.size()) testSound.clear();   // its room kept: nothing freed on the audio thread
    }
    if (outputLevelGetter.use_count() > 1) outputLevelGetter->updateLevel (outs, numOuts, numSamples);
}

void DeviceManager::deviceStarting (Device* device)
{
    loadMeasurer.reset (device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples());
    updateCurrentSetup();
    {
        const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
        const auto channels = (size_t) std::max (1, device->getActiveOutputChannels().countNumberOfSetBits());
        const auto length = (size_t) std::max (1, device->getCurrentBufferSizeSamples());
        tempBuffer.assign (channels, std::vector<float> (length));
        tempChans.assign (channels, nullptr);
        for (size_t i = callbacks.size(); i-- > 0;) callbacks[i]->audioDeviceAboutToStart (device);
    }
    sendChangeMessage();
}

void DeviceManager::deviceStopped()
{
    sendChangeMessage();
    const std::lock_guard<std::recursive_mutex> sl (audioCallbackLock);
    loadMeasurer.reset();
    for (size_t i = callbacks.size(); i-- > 0;) callbacks[i]->audioDeviceStopped();
}

} // namespace kf::audio
