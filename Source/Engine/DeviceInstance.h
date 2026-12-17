/*
    kal::DeviceInstance - a device as Kalibre holds it: one of Kalibre's own processors
    (kf::audio::Processor: a built-in device, or a plug-in Kalibre hosts, apart
    or not) with what JUCE's plug-in instance gave Kalibre around it (stage 6,
    decision 0199, layer 7, piece 5c, step 4): its description, its sets of
    channels on and off, latency, bypass, programs, state, play head, offline,
    its parameters (Kalibre's own), and who listens to it.

    By JUCE's names (AudioProcessor's), so callers change type more than words.
    While the graph is still JUCE's, OwnProcessor shows a device to JUCE; once the
    graph holds devices (step 4's last part) that goes.

    - Sets of channels: each set's channels now (0: off), as JUCE's buses, set by
      whoever plays it, checked with the processor (supportsBuses, canApplyBuses)
      and told to it (setBuses). Its holder is told when they change.
    - Listeners: JUCE's AudioProcessorListener's calls, with the device: a
      parameter's change and gestures (told after the parameter's own
      listeners, as JUCE's), and the device's changes (latency, programs,
      parameters' names, its own settings).
    - Playing: suspended, it's silent; each block is played under its callback
      lock, as JUCE's graph plays a processor.
*/

#pragma once

#include "Locks.h"
#include "Plugin.h"
#include "PluginDescription.h"
#include "Processor.h"

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <typeindex>
#include <vector>

namespace juce { class AudioPluginInstance; }

namespace kal
{

class DevicePanel;

class DeviceInstance : private kf::audio::Parameter::Listener
{
public:
    explicit DeviceInstance (std::unique_ptr<kf::audio::Processor>);
    ~DeviceInstance() override;

    kf::audio::Processor& get() noexcept { return *own; }
    const kf::audio::Processor& get() const noexcept { return *own; }
    kf::plugins::Plugin* asPlugin() const noexcept { return plugin; }   // a hosted plug-in's extras, if it's one

    // How JUCE sees it (an OwnProcessor borrowing it), made when first asked and kept
    // with it: for what's still JUCE's, the graph's nodes and the windows (0199 layer 7,
    // piece 5c, step 4, part 3). Gone with them.
    juce::AudioPluginInstance& juceFace();
    juce::AudioPluginInstance* juceFaceIfMade() const noexcept { return face.get(); }

    // Its window, of Kalibre's own (0199 layer 7, piece 5c, step 5): whether it has one (a
    // plug-in's own, or the panel Kalibre gives its kind), the one open, if any, and making
    // one, as JUCE's processor makes its editor: none while one's open. Opened with
    // editors::open (DeviceInstance&).
    bool hasEditor() const;
    DevicePanel* getActiveEditor() const noexcept { return activePanel; }
    DevicePanel* createEditorAndMakeActive();
    DevicePanel* createEditor();   // one made, not made active (JUCE's createEditor)
    void panelGone (DevicePanel*) noexcept;   // a panel says it's going (JUCE's editorBeingDeleted)

    // The panel each kind of device of Kalibre's own shows, given by the app (null: none).
    template <typename T>
    static void setPanel (std::function<DevicePanel* (DeviceInstance&, T&)> make)
    {
        auto& all = panels();
        if (! make) { all.erase (std::type_index (typeid (T))); return; }
        all[std::type_index (typeid (T))] = [make] (DeviceInstance& d) { return make (d, static_cast<T&> (d.get())); };
    }
    static bool hasPanel (const kf::audio::Processor& p) { return panels().count (std::type_index (typeid (p))) > 0; }

    //==========================================================================
    // What it is.
    kf::String getName() const { return own->getName(); }
    // A device of Kalibre's own, as the plug-in list knows it ("Kalibre" format); a hosted plug-in, as it says.
    kf::plugins::Description getPluginDescription() const;
    bool acceptsMidi() const { return own->acceptsMidi(); }
    bool producesMidi() const { return own->producesMidi(); }
    bool isMidiEffect() const { return own->isMidiEffect(); }
    double getTailLengthSeconds() const { return own->getTailLengthSeconds(); }

    //==========================================================================
    // Its sets of channels (JUCE's buses): each with its name, the channels it was made
    // with, and its channels now (0: off).
    class Bus
    {
    public:
        const kf::String& getName() const noexcept { return name; }
        bool isEnabled() const noexcept { return channels > 0; }
        bool isEnabledByDefault() const noexcept { return onByDefault; }
        int getNumberOfChannels() const noexcept { return channels; }
        int getDefaultChannels() const noexcept { return made; }
        int getLastEnabledChannels() const noexcept { return lastOn; }   // JUCE's getLastEnabledLayout().size()
        // On with the channels it last had (or was made with), or off: if the device takes it.
        bool enable (bool on = true);

    private:
        friend class DeviceInstance;
        DeviceInstance* device = nullptr;
        bool input = true;
        int index = 0;
        kf::String name;
        int made = 2, channels = 0, lastOn = 2;
        bool onByDefault = false;
    };
    // Every set's channels, inputs then outputs, main first (0: off).
    struct Layout
    {
        std::vector<int> inputs, outputs;
        bool operator== (const Layout&) const = default;
    };

    int getBusCount (bool input) const noexcept { return (int) (input ? ins : outs).size(); }
    Bus* getBus (bool input, int index) noexcept;
    const Bus* getBus (bool input, int index) const noexcept;
    Layout getBusesLayout() const;
    // As JUCE's: the same number of sets, and the device says it can play them.
    bool checkBusesLayoutSupported (const Layout&) const;
    // Set, if the device takes them now (canApplyBuses); its holder told.
    bool setBusesLayout (const Layout&);
    // Set as its holder settled them (JUCE's side, while the graph is JUCE's): not asked again.
    void takeLayout (const Layout& l)
    {
        if (l.inputs.size() == ins.size() && l.outputs.size() == outs.size()) applyLayout (l);
    }
    int getTotalNumInputChannels() const noexcept;
    int getTotalNumOutputChannels() const noexcept;
    int getMainBusNumInputChannels() const noexcept { return ins.empty() ? 0 : ins[0].channels; }
    int getMainBusNumOutputChannels() const noexcept { return outs.empty() ? 0 : outs[0].channels; }
    // Where a set's channel is in a block's buffer: each direction's sets follow one another from 0.
    int getChannelIndexInProcessBlockBuffer (bool input, int bus, int channel) const noexcept;
    // JUCE's setPlayConfigDetails: the main sets this many channels, the others off, and this rate.
    void setPlayConfigDetails (int inputs, int outputs, double sampleRate, int blockSize);
    std::function<void()> busesChanged;   // its holder (OwnProcessor, while the graph is JUCE's)

    //==========================================================================
    int getLatencySamples() const noexcept { return own->getLatencySamples(); }

    const std::vector<kf::audio::Parameter*>& getParameters() const noexcept { return own->getParameters(); }
    kf::audio::Parameter* getBypassParameter() const { return plugin != nullptr ? plugin->getBypassParameter() : nullptr; }
    std::function<void()> parametersReplaced;   // a plug-in gave its list anew: its holder told

    //==========================================================================
    // Who listens (JUCE's AudioProcessorListener, by its names).
    struct ChangeDetails
    {
        bool latencyChanged = false, parameterInfoChanged = false, programChanged = false, nonParameterStateChanged = false;
    };
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void audioProcessorParameterChanged (DeviceInstance*, int index, float newValue) = 0;
        virtual void audioProcessorChanged (DeviceInstance*, const ChangeDetails&) = 0;
        virtual void audioProcessorParameterChangeGestureBegin (DeviceInstance*, int index) { (void) index; }
        virtual void audioProcessorParameterChangeGestureEnd (DeviceInstance*, int index) { (void) index; }
    };
    void addListener (Listener*);
    void removeListener (Listener*);
    // Its own settings changed (not a parameter's), as JUCE's updateHostDisplay: every listener told.
    void updateHostDisplay (const ChangeDetails&);

    //==========================================================================
    // Playing.
    void setRateAndBufferSizeDetails (double sampleRate, int blockSize) noexcept { rate = sampleRate; block = blockSize; }
    double getSampleRate() const noexcept { return rate.load(); }
    int getBlockSize() const noexcept { return block.load(); }
    void prepareToPlay (double sampleRate, int blockSize);
    void releaseResources() { own->releaseResources(); }
    void reset() { own->reset(); }
    // A block, played in place: silent while suspended; under its callback lock.
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&);
    // Bypassed: a plug-in's own way, if it has one; else as any JUCE processor (the outputs
    // past the main input's channels silent, the rest passed through).
    void processBlockBypassed (kf::audio::Buffer<float>&, kf::midi::Buffer&);
    void setNonRealtime (bool offline) noexcept;
    bool isNonRealtime() const noexcept { return offline.load(); }
    void suspendProcessing (bool shouldBeSuspended);
    bool isSuspended() const noexcept { return suspended.load(); }
    const kf::CriticalSection& getCallbackLock() const noexcept { return callbackLock; }
    void setPlayHead (const kf::audio::PlayHead* p) noexcept { own->setPlayHead (p); }
    const kf::audio::PlayHead* getPlayHead() const noexcept { return own->getPlayHead(); }

    //==========================================================================
    int getNumPrograms() const { return own->getNumPrograms(); }
    int getCurrentProgram() const { return own->getCurrentProgram(); }
    void setCurrentProgram (int i) { own->setCurrentProgram (i); }
    kf::String getProgramName (int i) const { return own->getProgramName (i); }
    std::vector<std::uint8_t> getStateInformation() const { return own->getState(); }
    void setStateInformation (const void* data, int size)
    {
        own->setState (static_cast<const std::uint8_t*> (data), (std::size_t) (size > 0 ? size : 0));
    }

private:
    std::unique_ptr<kf::audio::Processor> own;
    std::unique_ptr<juce::AudioPluginInstance> face;   // destroyed first, by the destructor
    DevicePanel* activePanel = nullptr;
    static std::map<std::type_index, std::function<DevicePanel* (DeviceInstance&)>>& panels();
    kf::plugins::Plugin* plugin = nullptr;
    std::vector<Bus> ins, outs;
    std::vector<Listener*> listeners;
    kf::CriticalSection listenerLock;
    kf::CriticalSection callbackLock;
    std::atomic<double> rate { 0.0 };
    std::atomic<int> block { 0 };
    std::atomic<bool> offline { false }, suspended { false };

    void parameterValueChanged (int index, float newValue) override;
    void parameterGestureChanged (int index, bool gestureIsStarting) override;
    void listenToParameters (bool listen);
    Layout nextBestLayout (const Layout& desired) const;
    void applyLayout (const Layout&);
    bool setChannelsOfBus (bool input, int index, int channels);
    void tellBuses();   // its sets' channels now, told to it, and its holder told
    template <typename Call> void tellListeners (Call&&);
};

// The processor a device holds, if it's of this kind (the graph's parts, 0199 layer 7, piece 5c).
template <typename T>
T* kfOf (DeviceInstance* d) noexcept
{
    return d != nullptr ? dynamic_cast<T*> (&d->get()) : nullptr;
}

} // namespace kal
