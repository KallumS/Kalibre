#include "Players.h"
#include "DeviceInstance.h"
#include "DevicePanel.h"
#include "PluginViewEditor.h"

#include <algorithm>
#include <cstdlib>

namespace kal
{

DeviceInstance::DeviceInstance (std::unique_ptr<kf::audio::Processor> p) : own (std::move (p))
{
    plugin = dynamic_cast<kf::plugins::Plugin*> (own.get());
    // Its sets as it makes them: each with the channels it's made with, on if it's on at first.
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
    // Its main sets set from inside it (setPlayConfigDetails, as a LADSPA plug-in's hosting does).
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
        if (found != panels().end()) return plugin->hasWindow() ? found->second (*this) : nullptr;
        auto v = KeptViews::back (*this);
        if (v == nullptr) v = plugin->openView();
        return v != nullptr ? new PluginViewEditor (*this, std::move (v)) : nullptr;
    }
    return found != panels().end() ? found->second (*this) : nullptr;
}

DevicePanel* DeviceInstance::createEditorAndMakeActive()
{
    // None while one's open.
    if (activePanel != nullptr) return nullptr;
    activePanel = createEditor();
    ++stirred;
    return activePanel;
}

void DeviceInstance::panelGone (DevicePanel* p) noexcept
{
    ++stirred;
    if (activePanel == p) activePanel = nullptr;
}

DeviceInstance::~DeviceInstance()
{
    KeptViews::close (*this);
    own->latencyChanged = nullptr;
    own->channelsAsked = nullptr;
    own->stateChanged = nullptr;
    if (plugin != nullptr) plugin->parametersReplaced = nullptr;
    listenToParameters (false);
    own.reset();
}

void DeviceInstance::listenToParameters (bool listen)
{
    for (auto* p : own->getParameters()) p->setOwner (listen ? this : nullptr);
}

//==============================================================================
void DeviceInstance::setStateInformation (const void* data, int size)
{
    auto bytes = std::string_view (static_cast<const char*> (data), (std::size_t) (size > 0 ? size : 0));
    // SINE's settings from another program can hold what makes it silent (0241).
    std::string mended;
    if (! bytes.empty() && plugin != nullptr && plugin->describePlugin().name.startsWithIgnoreCase ("SINE Player"))
        if (mended = players::sineMended (std::string (bytes)); ! mended.empty()) bytes = mended;
    own->setState (reinterpret_cast<const std::uint8_t*> (bytes.data()), bytes.size());
    own->wake();
    ++stirred;
}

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

// The layout asked for, if the device can play it. Else the nearest it can: set by set
// (the outputs, then the inputs), each set the layout asked for gives another number of
// channels tries, keeping the first the device takes, in this order: that set changed
// alone; with the set across from it (the same place on the other side) changed the same;
// with that one at what it was made with; every set on both sides at that number; and, if
// what this set was made with is nearer what was asked than the best so far, this set at
// that (the set across from it as the tries before it left it).
DeviceInstance::Layout DeviceInstance::nextBestLayout (const Layout& desired) const
{
    if (checkBusesLayoutSupported (desired)) return desired;
    const Layout original = getBusesLayout();
    Layout best = original;
    const auto takes = [&] (const Layout& l)
    {
        if (! checkBusesLayoutSupported (l)) return false;
        best = l;
        return true;
    };
    for (const bool input : { false, true })
    {
        const auto side = [input] (Layout& l) -> std::vector<int>& { return input ? l.inputs : l.outputs; };
        const auto across = [input] (Layout& l) -> std::vector<int>& { return input ? l.outputs : l.inputs; };
        const auto& asked = input ? desired.inputs : desired.outputs;
        const auto& was = input ? original.inputs : original.outputs;
        for (size_t b = 0; b < asked.size(); ++b)
        {
            const int want = asked[b];
            if (was[b] == want) continue;
            Layout trying = best;
            side (trying)[b] = want;
            if (takes (trying)) continue;
            if (getBusCount (! input) > (int) b)
            {
                across (trying)[b] = want;
                if (takes (trying)) continue;
                across (trying)[b] = getBus (! input, (int) b)->made;
                if (takes (trying)) continue;
            }
            const Layout allAlike { std::vector<int> (ins.size(), want), std::vector<int> (outs.size(), want) };
            if (takes (allAlike)) continue;
            const int made = getBus (input, (int) b)->made;
            if (std::abs (made - want) < std::abs (side (best)[b] - want))
            {
                side (trying)[b] = made;
                takes (trying);
            }
        }
    }
    return best;
}

// Each set's channels as the layout says; a set left on remembers them (Bus::enable turns
// it on again with them). Told, if anything changed.
void DeviceInstance::applyLayout (const Layout& l)
{
    if (l == getBusesLayout()) return;
    const auto set = [] (std::vector<Bus>& buses, const std::vector<int>& channels)
    {
        for (size_t i = 0; i < buses.size(); ++i)
        {
            buses[i].channels = channels[i];
            if (channels[i] > 0) buses[i].lastOn = channels[i];
        }
    };
    set (ins, l.inputs);
    set (outs, l.outputs);
    tellBuses();
}

// One set's channels changed: the nearest layout the device can play with that, taken
// only if it gives the set what was asked.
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

// The main sets' channels (each as setChannelsOfBus sets one), every other set off, and the rate.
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

// Last added first; a listener removed during the calls isn't called after.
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
    ++stirred;
    tellListeners ([&] (Listener& l) { l.audioProcessorChanged (this, d); });
}

void DeviceInstance::parameterValueChanged (int index, float v)
{
    ++stirred;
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
    // Its rate isn't set by this: whoever plays it sets it first (the graph's node,
    // TimedPlugin), and a plug-in's window told the rate hears that (0199 layer 7, piece 5c,
    // step 5).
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
