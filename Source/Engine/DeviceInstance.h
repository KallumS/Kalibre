/*
    kal::DeviceInstance - a device as Kalibre holds it: one of Kalibre's own processors
    (kf::audio::Processor: a built-in device, or a plug-in Kalibre hosts, apart
    or not) with what Kalibre keeps around it (stage 6, decision 0199, layer 7,
    piece 5c, step 4): its description, its sets of channels on and off,
    latency, bypass, programs, state, play head, offline, its parameters, and
    who listens to it. The graph holds devices.

    - Sets of channels: each set's channels now (0: off), set by whoever plays
      it, checked with the processor (supportsBuses, canApplyBuses) and told
      to it (setBuses). Its holder is told when they change.
    - Listeners: a parameter's change and gestures (told after the
      parameter's own listeners), and the device's changes (latency,
      programs, parameters' names, its own settings).
    - Playing: suspended, it's silent; each block is played under its
      callback lock.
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

    // Its window, of Kalibre's own (0199 layer 7, piece 5c, step 5): whether it has one (a
    // plug-in's own, or the panel Kalibre gives its kind), the one open, if any, and making
    // one: none while one's open. Opened with
    // editors::open (DeviceInstance&).
    bool hasEditor() const;
    DevicePanel* getActiveEditor() const noexcept { return activePanel; }
    DevicePanel* createEditorAndMakeActive();
    DevicePanel* createEditor();   // one made, not made active
    void panelGone (DevicePanel*) noexcept;   // a panel says it's going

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
    bool tailNeverEnds() const { return own->tailNeverEnds(); }

    //==========================================================================
    // Its sets of channels: each with its name, the channels it was made
    // with, and its channels now (0: off).
    class Bus
    {
    public:
        const kf::String& getName() const noexcept { return name; }
        bool isEnabled() const noexcept { return channels > 0; }
        bool isEnabledByDefault() const noexcept { return onByDefault; }
        int getNumberOfChannels() const noexcept { return channels; }
        int getDefaultChannels() const noexcept { return made; }
        int getLastEnabledChannels() const noexcept { return lastOn; }   // what it had when last on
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
    // The same number of sets, and the device says it can play them.
    bool checkBusesLayoutSupported (const Layout&) const;
    // Set, if the device takes them now (canApplyBuses); its holder told.
    bool setBusesLayout (const Layout&);
    int getTotalNumInputChannels() const noexcept;
    int getTotalNumOutputChannels() const noexcept;
    int getMainBusNumInputChannels() const noexcept { return ins.empty() ? 0 : ins[0].channels; }
    int getMainBusNumOutputChannels() const noexcept { return outs.empty() ? 0 : outs[0].channels; }
    // Where a set's channel is in a block's buffer: each direction's sets follow one another from 0.
    int getChannelIndexInProcessBlockBuffer (bool input, int bus, int channel) const noexcept;
    // The main sets this many channels, the others off, and this rate.
    void setPlayConfigDetails (int inputs, int outputs, double sampleRate, int blockSize);
    std::function<void()> busesChanged;   // its holder, if one shows it elsewhere

    //==========================================================================
    int getLatencySamples() const noexcept { return own->getLatencySamples(); }

    const std::vector<kf::audio::Parameter*>& getParameters() const noexcept { return own->getParameters(); }
    kf::audio::Parameter* getBypassParameter() const { return plugin != nullptr ? plugin->getBypassParameter() : nullptr; }
    std::function<void()> parametersReplaced;   // a plug-in gave its list anew: its holder told

    //==========================================================================
    // Who listens.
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
    // Its own settings changed (not a parameter's): every listener told.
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
    // Bypassed: a plug-in's own way, if it has one; else the outputs past the main input's
    // channels silent, the rest passed through.
    void processBlockBypassed (kf::audio::Buffer<float>&, kf::midi::Buffer&);
    void setNonRealtime (bool offline) noexcept;
    bool isNonRealtime() const noexcept { return offline.load(); }
    void setPerNote (bool on) noexcept { own->setPerNote (on); }   // its track is MPE (0208)
    void suspendProcessing (bool shouldBeSuspended);
    bool isSuspended() const noexcept { return suspended.load(); }
    const kf::CriticalSection& getCallbackLock() const noexcept { return callbackLock; }
    void setPlayHead (const kf::audio::PlayHead* p) noexcept { own->setPlayHead (p); }
    const kf::audio::PlayHead* getPlayHead() const noexcept { return own->getPlayHead(); }

    //==========================================================================
    int getNumPrograms() const { return own->getNumPrograms(); }
    int getCurrentProgram() const { return own->getCurrentProgram(); }
    void setCurrentProgram (int i) { own->setCurrentProgram (i); own->wake(); ++stirred; }
    kf::String getProgramName (int i) const { return own->getProgramName (i); }
    std::vector<std::uint8_t> getStateInformation() const { return own->getState(); }
    void setStateInformation (const void* data, int size)
    {
        own->setState (static_cast<const std::uint8_t*> (data), (std::size_t) (size > 0 ? size : 0));
        own->wake();
        ++stirred;
    }

    // Whether its settings may be other than when they were last known (0220): a plug-in's can
    // take long to give (a SINE Player's 23 ms), so an edit asks only those of which something's
    // been turned, given or told since, or whose window is open. What a plug-in changes by
    // itself, telling nobody, isn't seen: whoever must have it all asks anyway. A device of
    // Kalibre's own is always asked. Message thread.
    bool settingsMayDiffer() const noexcept { return plugin == nullptr || activePanel.load() != nullptr || stirred.load() != knownAt; }
    void settingsKnown() noexcept { knownAt = stirred.load(); }   // before they're asked for, or once they're given

private:
    std::unique_ptr<kf::audio::Processor> own;
    std::atomic<DevicePanel*> activePanel { nullptr };   // read on the audio thread too: whether one is open (0202)
    static std::map<std::type_index, std::function<DevicePanel* (DeviceInstance&)>>& panels();
    kf::plugins::Plugin* plugin = nullptr;
    std::vector<Bus> ins, outs;
    std::vector<Listener*> listeners;
    kf::CriticalSection listenerLock;
    kf::CriticalSection callbackLock;
    std::atomic<double> rate { 0.0 };
    std::atomic<int> block { 0 };
    std::atomic<bool> offline { false }, suspended { false };
    std::atomic<std::uint32_t> stirred { 1 };   // counts what may have changed its settings
    std::uint32_t knownAt = 0;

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
