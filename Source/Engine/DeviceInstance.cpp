#include "DeviceInstance.h"
#include "OwnProcessor.h"
#include "DevicePanel.h"
#include "PluginViewEditor.h"

#include <algorithm>
#include <cstdlib>

namespace kal
{

DeviceInstance::DeviceInstance (std::unique_ptr<kf::audio::Processor> p) : own (std::move (p))
{
    plugin = dynamic_cast<kf::plugins::Plugin*> (own.get());
    // Its sets as it makes them (JUCE's BusesProperties): each with the channels it's made
    // with, on if it's on at first.
    const auto l = own->layout();
    auto add = [this] (bool input, const kf::String& name, int channels, bool on)
    {
        auto& list = input ? ins : outs;
        Bus b;
        b.device = this;
        b.input = input;
        b.index = (int) list.size();
        b.name = name;
        b.made = b.lastOn = channels;
        b.channels = on ? channels : 0;
        b.onByDefault = on;
        list.push_back (std::move (b));
    };
    if (l.inputs > 0) add (true, l.inputName, l.inputs, l.inputOnAtFirst);
    if (l.outputs > 0) add (false, l.outputName, l.outputs, l.outputOnAtFirst);
    for (const auto& b : l.moreInputs) add (true, b.name, b.channels, b.onAtFirst);
    for (const auto& b : l.moreOutputs) add (false, b.name, b.channels, b.onAtFirst);
    tellBuses();

    own->latencyChanged = [this]
    {
        ChangeDetails d;
        d.latencyChanged = true;
        updateHostDisplay (d);
    };
    // Its main sets set from inside it (JUCE's setPlayConfigDetails, as a LADSPA plug-in's hosting does).
    own->channelsAsked = [this] (int i, int o, double r, int b) { setPlayConfigDetails (i, o, r, b); };
    own->stateChanged = [this] (kf::audio::Processor::Changed c)
    {
        using C = kf::audio::Processor::Changed;
        ChangeDetails d;
        d.programChanged = c == C::all || c == C::parameterInfo;
        d.parameterInfoChanged = c == C::parameterInfo || c == C::parameterNames;
        d.nonParameterStateChanged = c == C::settings;
        updateHostDisplay (d);
    };
    if (plugin != nullptr)
        plugin->parametersReplaced = [this]
        {
            listenToParameters (true);
            if (parametersReplaced) parametersReplaced();
        };
    listenToParameters (true);
}

bool DeviceInstance::hasEditor() const
{
    if (plugin != nullptr) return plugin->hasWindow();
    return hasPanel (*own);
}

std::map<std::type_index, std::function<DevicePanel* (DeviceInstance&)>>& DeviceInstance::panels()
{
    static std::map<std::type_index, std::function<DevicePanel* (DeviceInstance&)>> all;
    return all;
}

DevicePanel* DeviceInstance::createEditor()
{
    auto found = panels().find (std::type_index (typeid (*own)));
    // A plug-in's own window: a view the system embeds (0199 layer 4); or, for a kind with a
    // panel of its own (a plug-in apart: its helper's window over it), that.
    if (plugin != nullptr)
    {
        if (! plugin->hasWindow()) return nullptr;
        if (found != panels().end()) return found->second (*this);
        auto v = plugin->openView();
        return v != nullptr ? new PluginViewEditor (*this, std::move (v)) : nullptr;
    }
    return found != panels().end() ? found->second (*this) : nullptr;
}

DevicePanel* DeviceInstance::createEditorAndMakeActive()
{
    // As JUCE's AudioProcessor::createEditorAndMakeActive: none while one's open.
    if (activePanel != nullptr) return nullptr;
    activePanel = createEditor();
    return activePanel;
}

void DeviceInstance::panelGone (DevicePanel* p) noexcept
{
    if (activePanel == p) activePanel = nullptr;
}

juce::AudioPluginInstance& DeviceInstance::juceFace()
{
    if (face == nullptr)
    {
        face = std::make_unique<OwnProcessor> (*this, OwnProcessor::Borrowed {});
        face->setRateAndBufferSizeDetails (getSampleRate(), getBlockSize());
    }
    return *face;
}

DeviceInstance::~DeviceInstance()
{
    // JUCE's face lets go of it (its stand-ins first), but stays while the device goes: a
    // plug-in closes its window through its holder as it's deleted. Then the face goes.
    if (face != nullptr) static_cast<OwnProcessor&> (*face).letGo();
    own->latencyChanged = nullptr;
    own->channelsAsked = nullptr;
    own->stateChanged = nullptr;
    if (plugin != nullptr) plugin->parametersReplaced = nullptr;
    listenToParameters (false);
    own.reset();
    face.reset();
}

void DeviceInstance::listenToParameters (bool listen)
{
    for (auto* p : own->getParameters()) p->setOwner (listen ? this : nullptr);
}

//==============================================================================
kf::plugins::Description DeviceInstance::getPluginDescription() const
{
    if (plugin != nullptr) return plugin->describePlugin();
    const auto said = own->describe();
    kf::plugins::Description d;
    d.name = getName();
    d.pluginFormatName = "Kalibre";
    d.manufacturerName = said.manufacturer;
    d.fileOrIdentifier = said.identifier;
    d.category = said.category;
    d.isInstrument = said.instrument;
    d.descriptiveName = said.descriptiveName;
    d.numInputChannels = own->layout().inputs;
    d.numOutputChannels = own->layout().outputs;
    return d;
}

//==============================================================================
DeviceInstance::Bus* DeviceInstance::getBus (bool input, int index) noexcept
{
    auto& list = input ? ins : outs;
    return index >= 0 && index < (int) list.size() ? &list[(size_t) index] : nullptr;
}

const DeviceInstance::Bus* DeviceInstance::getBus (bool input, int index) const noexcept
{
    return const_cast<DeviceInstance*> (this)->getBus (input, index);
}

DeviceInstance::Layout DeviceInstance::getBusesLayout() const
{
    Layout l;
    for (auto& b : ins) l.inputs.push_back (b.channels);
    for (auto& b : outs) l.outputs.push_back (b.channels);
    return l;
}

bool DeviceInstance::checkBusesLayoutSupported (const Layout& l) const
{
    if (l.inputs.size() != ins.size() || l.outputs.size() != outs.size()) return false;
    return own->supportsBuses (l.inputs, l.outputs);
}

bool DeviceInstance::setBusesLayout (const Layout& l)
{
    if (l == getBusesLayout()) return true;
    if (l.inputs.size() != ins.size() || l.outputs.size() != outs.size()) return false;
    if (! own->canApplyBuses (l.inputs, l.outputs)) return false;
    applyLayout (l);
    return true;
}

// JUCE's getNextBestLayout, each set compared by its channels: the layout asked for if the
// device can play it; else, set by set (outputs first), the nearest it can.
DeviceInstance::Layout DeviceInstance::nextBestLayout (const Layout& desired) const
{
    if (checkBusesLayoutSupported (desired)) return desired;
    const Layout original = getBusesLayout();
    Layout best = original;
    for (int dir = 0; dir < 2; ++dir)
    {
        const bool isInput = dir > 0;
        const auto& requested = isInput ? desired.inputs : desired.outputs;
        const auto& was = isInput ? original.inputs : original.outputs;
        for (size_t b = 0; b < requested.size(); ++b)
        {
            if (was[b] == requested[b]) continue;
            Layout current = best;
            auto here = [&] () -> int& { return (isInput ? current.inputs : current.outputs)[b]; };
            here() = requested[b];
            if (checkBusesLayoutSupported (current)) { best = current; continue; }
            const bool opposite = ! isInput;
            if (getBusCount (opposite) > (int) b)
            {
                auto& other = (opposite ? current.inputs : current.outputs)[b];
                other = requested[b];
                if (checkBusesLayoutSupported (current)) { best = current; continue; }
                other = getBus (opposite, (int) b)->made;
                if (checkBusesLayoutSupported (current)) { best = current; continue; }
            }
            Layout same;
            same.inputs.assign (ins.size(), requested[b]);
            same.outputs.assign (outs.size(), requested[b]);
            if (checkBusesLayoutSupported (same)) { best = same; continue; }
            const int distance = std::abs ((isInput ? best.inputs : best.outputs)[b] - requested[b]);
            const int made = getBus (isInput, (int) b)->made;
            if (std::abs (made - requested[b]) < distance)
            {
                here() = made;   // JUCE's: the state tried last (the other side's set as left), with its own
                if (checkBusesLayoutSupported (current)) best = current;
            }
        }
    }
    return best;
}

// JUCE's applyBusLayouts: each set's channels, the last ones it had on kept; told if it changed.
void DeviceInstance::applyLayout (const Layout& l)
{
    if (l == getBusesLayout()) return;
    for (size_t i = 0; i < ins.size(); ++i) { ins[i].channels = l.inputs[i]; if (l.inputs[i] > 0) ins[i].lastOn = l.inputs[i]; }
    for (size_t i = 0; i < outs.size(); ++i) { outs[i].channels = l.outputs[i]; if (l.outputs[i] > 0) outs[i].lastOn = l.outputs[i]; }
    tellBuses();
}

// JUCE's setChannelLayoutOfBus: the next best layout for the change, applied if it gives the
// set what was asked (not asked about again).
bool DeviceInstance::setChannelsOfBus (bool input, int index, int channels)
{
    if (getBus (input, index) == nullptr) return false;
    Layout desired = getBusesLayout();
    (input ? desired.inputs : desired.outputs)[(size_t) index] = channels;
    const auto best = nextBestLayout (desired);
    if ((input ? best.inputs : best.outputs)[(size_t) index] != channels) return false;
    applyLayout (best);
    return true;
}

bool DeviceInstance::Bus::enable (bool on)
{
    if (isEnabled() == on) return true;
    return device->setChannelsOfBus (input, index, on ? lastOn : 0);
}

int DeviceInstance::getTotalNumInputChannels() const noexcept
{
    int n = 0;
    for (auto& b : ins) n += b.channels;
    return n;
}

int DeviceInstance::getTotalNumOutputChannels() const noexcept
{
    int n = 0;
    for (auto& b : outs) n += b.channels;
    return n;
}

int DeviceInstance::getChannelIndexInProcessBlockBuffer (bool input, int bus, int channel) const noexcept
{
    const auto& list = input ? ins : outs;
    int at = 0;
    for (int i = 0; i < bus && i < (int) list.size(); ++i) at += list[(size_t) i].channels;
    return at + channel;
}

// JUCE's setPlayConfigDetails: the main sets' channels (each as setChannelLayoutOfBus),
// every other set off (disableNonMainBuses), and the rate.
void DeviceInstance::setPlayConfigDetails (int inputs, int outputs, double sampleRate, int blockSize)
{
    if (getTotalNumInputChannels() != inputs) setChannelsOfBus (true, 0, inputs);
    if (getTotalNumOutputChannels() != outputs) setChannelsOfBus (false, 0, outputs);
    Layout l = getBusesLayout();
    for (size_t i = 1; i < l.inputs.size(); ++i) l.inputs[i] = 0;
    for (size_t i = 1; i < l.outputs.size(); ++i) l.outputs[i] = 0;
    setBusesLayout (l);
    setRateAndBufferSizeDetails (sampleRate, blockSize);
}

void DeviceInstance::tellBuses()
{
    auto l = getBusesLayout();
    own->setBuses (std::move (l.inputs), std::move (l.outputs));
    if (busesChanged) busesChanged();
}

//==============================================================================
void DeviceInstance::addListener (Listener* l)
{
    const kf::ScopedLock sl (listenerLock);
    if (std::find (listeners.begin(), listeners.end(), l) == listeners.end()) listeners.push_back (l);
}

void DeviceInstance::removeListener (Listener* l)
{
    const kf::ScopedLock sl (listenerLock);
    listeners.erase (std::remove (listeners.begin(), listeners.end(), l), listeners.end());
}

// Last added first, as JUCE's; a listener removed during the calls isn't called after.
template <typename Call>
void DeviceInstance::tellListeners (Call&& call)
{
    for (int i = 0;; ++i)
    {
        Listener* l = nullptr;
        {
            const kf::ScopedLock sl (listenerLock);
            const int n = (int) listeners.size();
            if (i >= n) return;
            l = listeners[(size_t) (n - 1 - i)];
        }
        call (*l);
    }
}

void DeviceInstance::updateHostDisplay (const ChangeDetails& d)
{
    tellListeners ([&] (Listener& l) { l.audioProcessorChanged (this, d); });
}

void DeviceInstance::parameterValueChanged (int index, float v)
{
    tellListeners ([&] (Listener& l) { l.audioProcessorParameterChanged (this, index, v); });
}

void DeviceInstance::parameterGestureChanged (int index, bool starting)
{
    tellListeners ([&] (Listener& l)
    {
        if (starting) l.audioProcessorParameterChangeGestureBegin (this, index);
        else l.audioProcessorParameterChangeGestureEnd (this, index);
    });
}

//==============================================================================
void DeviceInstance::prepareToPlay (double sampleRate, int blockSize)
{
    // Its rate isn't set by this, as JUCE's processor's isn't: whoever plays it sets it first
    // (the graph's node, TimedPlugin, as JUCE's graph did), and a plug-in's window told the
    // rate hears that (0199 layer 7, piece 5c, step 5).
    tellBuses();
    own->prepareToPlay (sampleRate, blockSize);
}

void DeviceInstance::processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    const kf::ScopedLock sl (callbackLock);
    if (suspended.load()) { audio.clear(); midi.clear(); return; }
    own->processBlock (audio, midi);
}

void DeviceInstance::processBlockBypassed (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    const kf::ScopedLock sl (callbackLock);
    if (suspended.load()) { audio.clear(); midi.clear(); return; }
    // A plug-in's own bypass, when it has one; any other device's own way, if it has one.
    if (plugin != nullptr ? plugin->getBypassParameter() != nullptr && plugin->processBlockBypassed (audio, midi)
                          : own->processBlockBypassed (audio, midi)) return;
    for (int ch = getMainBusNumInputChannels(); ch < std::min (getTotalNumOutputChannels(), audio.getNumChannels()); ++ch)
        audio.clear (ch, 0, audio.getNumSamples());
}

void DeviceInstance::setNonRealtime (bool off) noexcept
{
    offline = off;
    own->setNonRealtime (off);
}

void DeviceInstance::suspendProcessing (bool shouldBeSuspended)
{
    const kf::ScopedLock sl (callbackLock);
    suspended = shouldBeSuspended;
}

} // namespace kal
