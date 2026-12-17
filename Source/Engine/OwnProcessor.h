/*
    OwnProcessor - a processor of Kalibre's own (kf::audio::Processor) held as
    a JUCE plug-in instance (a device of the "Kalibre" format), so JUCE's
    graph, the plug-in manager and every caller of JUCE's processors can play it
    (stage 6, decision 0199, layer 3). Devices move to Kalibre's own one at a
    time behind it; it goes when the graph and the hosts are Kalibre's own.

    A block goes over as the very same samples and MIDI bytes: Kalibre's
    buffer points at JUCE's channels (nothing copied), the MIDI's bytes are
    JUCE's MidiBuffer's own layout, and JUCE's "cleared" mark is carried in
    and back, so silence stays marked silence for whatever plays next.
    Its latency is told to JUCE's graph whenever it changes. Each of its
    parameters is shown to JUCE as a stand-in (a RangedAudioParameter with
    the very same range, words and steps) and every change and gesture
    passes both ways: one made through JUCE's (a host, automation) reaches
    the parameter's own listeners, one made on Kalibre's reaches JUCE's.

    kfOf<T> finds the device of Kalibre's own a JUCE processor holds.
*/

#pragma once

#include <map>
#include <typeindex>

#include <juce_audio_processors/juce_audio_processors.h>

#include "DeviceInstance.h"
#include "OwnTypes.h"
#include "Processor.h"
#include "Plugin.h"
#include "OwnPlugins.h"
#include "PluginViewEditor.h"

#include <algorithm>
#include <memory>

namespace kal
{

// A parameter of Kalibre's own and the JUCE one standing for it, joined: every change and
// gesture on either side passes to the other, once (not sent back).
class ParameterBridge
{
public:
    ParameterBridge (juce::AudioProcessorParameter& j, kf::audio::Parameter& k) : theirs (j), own (k)
    {
        own.addListener (&fromOwn);
        theirs.addListener (&fromJuce);
    }
    ~ParameterBridge() { own.removeListener (&fromOwn); theirs.removeListener (&fromJuce); }

private:
    juce::AudioProcessorParameter& theirs;
    kf::audio::Parameter& own;
    // A change on its way across, on this thread: not sent back (another thread's isn't hidden).
    struct Crossing
    {
        const ParameterBridge* was;
        static const ParameterBridge*& now() { static thread_local const ParameterBridge* c = nullptr; return c; }
        explicit Crossing (const ParameterBridge& h) : was (now()) { now() = &h; }
        ~Crossing() { now() = was; }
    };
    bool crossing() const { return Crossing::now() == this; }

    // Kalibre's side changed: JUCE's listeners told.
    struct FromOwn : kf::audio::Parameter::Listener
    {
        ParameterBridge& h;
        explicit FromOwn (ParameterBridge& o) : h (o) {}
        void parameterValueChanged (int, float v) override
        {
            if (h.crossing()) return;
            Crossing c (h);
            h.theirs.sendValueChangedMessageToListeners (v);
        }
        void parameterGestureChanged (int, bool starting) override
        {
            if (h.crossing()) return;
            Crossing c (h);
            if (starting) h.theirs.beginChangeGesture(); else h.theirs.endChangeGesture();
        }
    } fromOwn { *this };

    // JUCE's side changed (a host, automation): Kalibre's listeners told.
    struct FromJuce : juce::AudioProcessorParameter::Listener
    {
        ParameterBridge& h;
        explicit FromJuce (ParameterBridge& o) : h (o) {}
        void parameterValueChanged (int, float v) override
        {
            if (h.crossing()) return;
            Crossing c (h);
            h.own.sendValueChangedMessageToListeners (v);
        }
        void parameterGestureChanged (int, bool starting) override
        {
            if (h.crossing()) return;
            Crossing c (h);
            if (starting) h.own.beginChangeGesture(); else h.own.endChangeGesture();
        }
    } fromJuce { *this };
};

// A parameter of Kalibre's own as JUCE sees it.
class HeldParameter : public juce::RangedAudioParameter
{
public:
    explicit HeldParameter (kf::audio::Parameter& p)
        : RangedAudioParameter (juce::ParameterID { toJuce (p.getParameterID()), p.getVersionHint() }, toJuce (p.getName()),
                                juce::AudioProcessorParameterWithIDAttributes().withLabel (toJuce (p.getLabel()))
                                                                               .withAutomatable (p.isAutomatable())
                                                                               .withMeta (p.isMetaParameter())
                                                                               .withInverted (p.isOrientationInverted())),
          own (p), range (rangeOf (p))
    {
    }
    ~HeldParameter() override { bridge.reset(); }
    kf::audio::Parameter& get() noexcept { return own; }
    float getValue() const override { return own.getValue(); }
    void setValue (float v) override { own.setValue (v); }
    float getDefaultValue() const override { return own.getDefaultValue(); }
    juce::String getText (float v, int length) const override { return toJuce (own.getText (v, length)); }
    float getValueForText (const juce::String& text) const override { return own.getValueForText (kf::String (text.toStdString())); }
    int getNumSteps() const override { return own.getNumSteps(); }
    bool isDiscrete() const override { return own.isDiscrete(); }
    bool isBoolean() const override { return own.isBoolean(); }
    const juce::NormalisableRange<float>& getNormalisableRange() const override { return range; }

private:
    kf::audio::Parameter& own;
    juce::NormalisableRange<float> range;
    std::unique_ptr<ParameterBridge> bridge = std::make_unique<ParameterBridge> (*this, own);

    // The same range: its ends, interval and skew, its mapping the parameter's own.
    static juce::NormalisableRange<float> rangeOf (kf::audio::Parameter& p)
    {
        auto* ranged = dynamic_cast<kf::audio::RangedParameter*> (&p);
        if (ranged == nullptr) return {};
        const auto& r = ranged->getNormalisableRange();
        juce::NormalisableRange<float> j (r.start, r.end,
                                          [&r] (float, float, float v) { return r.convertFrom0to1 (v); },
                                          [&r] (float, float, float v) { return r.convertTo0to1 (v); },
                                          [&r] (float, float, float v) { return r.snapToLegalValue (v); });
        j.interval = r.interval;
        j.skew = r.skew;
        j.symmetricSkew = r.symmetricSkew;
        return j;
    }
};

// A hosted plug-in's parameter of Kalibre's own as JUCE sees it: as JUCE's hosting gives
// one (a hosted parameter, not a ranged one), every answer the parameter's own.
class HeldPluginParameter : public juce::AudioPluginInstance::HostedParameter
{
public:
    explicit HeldPluginParameter (kf::audio::Parameter& p) : own (p) {}
    ~HeldPluginParameter() override { bridge.reset(); }
    kf::audio::Parameter& get() noexcept { return own; }
    float getValue() const override { return own.getValue(); }
    void setValue (float v) override { own.setValue (v); }
    float getDefaultValue() const override { return own.getDefaultValue(); }
    juce::String getName (int length) const override { return toJuce (own.getName (length)); }
    juce::String getLabel() const override { return toJuce (own.getLabel()); }
    juce::String getText (float v, int length) const override { return toJuce (own.getText (v, length)); }
    juce::String getCurrentValueAsText() const override { return toJuce (own.getCurrentValueAsText()); }
    float getValueForText (const juce::String& text) const override { return own.getValueForText (kf::String (text.toStdString())); }
    int getNumSteps() const override { return own.getNumSteps(); }
    bool isDiscrete() const override { return own.isDiscrete(); }
    bool isBoolean() const override { return own.isBoolean(); }
    bool isAutomatable() const override { return own.isAutomatable(); }
    bool isMetaParameter() const override { return own.isMetaParameter(); }
    bool isOrientationInverted() const override { return own.isOrientationInverted(); }
    juce::StringArray getAllValueStrings() const override
    {
        juce::StringArray all;
        for (auto& w : own.getAllValueStrings()) all.add (toJuce (w));
        return all;
    }
    juce::String getParameterID() const override { return toJuce (own.getParameterID()); }

private:
    kf::audio::Parameter& own;
    std::unique_ptr<ParameterBridge> bridge = std::make_unique<ParameterBridge> (*this, own);
};

// The parameter of Kalibre's own a JUCE one stands for, if it's one.
inline kf::audio::Parameter* kfParameterOf (juce::AudioProcessorParameter* p) noexcept
{
    if (auto* held = dynamic_cast<HeldParameter*> (p)) return &held->get();
    if (auto* held = dynamic_cast<HeldPluginParameter*> (p)) return &held->get();
    return nullptr;
}

class OwnProcessor : public juce::AudioPluginInstance,
                     private DeviceInstance::Listener
{
public:
    explicit OwnProcessor (std::unique_ptr<kf::audio::Processor> p) : OwnProcessor (std::make_unique<DeviceInstance> (std::move (p))) {}
    // A device of Kalibre's own (0199 layer 7, piece 5c, step 4) shown to JUCE: its sets of
    // channels, latency and changes are the device's, kept the same on both sides.
    explicit OwnProcessor (std::unique_ptr<DeviceInstance> d) : OwnProcessor (*d, Borrowed {}) { owned = std::move (d); }
    // Borrowing one the device keeps for itself (DeviceInstance::juceFace), for what's
    // still JUCE's: the graph's nodes and the windows (0199 layer 7, piece 5c, step 4, part 3).
    struct Borrowed {};
    OwnProcessor (DeviceInstance& d, Borrowed)
        : AudioPluginInstance (busesFor (d)), held (&d), own (&held->get()),
          plugin (held->asPlugin())
    {
        syncFromDevice();
        setLatencySamples (held->getLatencySamples());
        held->busesChanged = [this] { syncFromDevice(); };
        held->addListener (this);
        if (plugin != nullptr)
        {
            pluginParameters();
            held->parametersReplaced = [this] { pluginParameters(); };
        }
        else
            for (auto* p : own->getParameters()) addHostedParameter (std::make_unique<HeldParameter> (*p));
    }
    ~OwnProcessor() override { letGo(); }

    // No longer the device's: its stand-ins go while the parameters they stand for are
    // still here, and it hears nothing more. A device lending it does this before the
    // device itself goes, which a plug-in's window is closed through (as JUCE's held
    // its plug-in: the window told by the holder, still there).
    void letGo()
    {
        if (gone) return;
        gone = true;
        held->removeListener (this);
        held->busesChanged = nullptr;
        held->parametersReplaced = nullptr;
        bypass = nullptr;
        bypassApart.reset();
        setHostedParameterTree ({});
    }

    DeviceInstance& device() noexcept { return *held; }
    kf::audio::Processor& get() noexcept { return *own; }
    const kf::audio::Processor& get() const noexcept { return *own; }

    const juce::String getName() const override { return toJuce (own->getName()); }
    // A device of Kalibre's own, as the plug-in list knows it; a hosted plug-in, as it says.
    void fillInPluginDescription (juce::PluginDescription& d) const override { d = toJuce (held->getPluginDescription()); }

    // A panel for each kind of device of Kalibre's own, given by the app.
    template <typename T>
    static void setPanel (std::function<juce::AudioProcessorEditor* (OwnProcessor&, T&)> make)
    {
        auto& all = panels();
        if (! make) { all.erase (std::type_index (typeid (T))); return; }
        all[std::type_index (typeid (T))] = [make] (OwnProcessor& o) { return make (o, static_cast<T&> (o.get())); };
    }

    void prepareToPlay (double rate, int block) override
    {
        const auto l = own->layout();
        const int channels = std::max ({ l.inputs, l.outputs, getTotalNumInputChannels(), getTotalNumOutputChannels(), 1 });
        // Room for its pointers and MIDI now, so a block never asks for memory.
        audio.setSize (channels, std::max (1, block));
        midi.ensureSize ((std::size_t) std::max (8192, room));   // the graph's least; it says when more is needed
        held->prepareToPlay (rate, block);
    }
    // Which of its sets of channels are on, as asked for (a sidechain routed to it).
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        std::vector<int> in, out;
        for (const auto& s : l.inputBuses) in.push_back (s.size());
        for (const auto& s : l.outputBuses) out.push_back (s.size());
        return own->supportsBuses (in, out);
    }
    bool canApplyBusesLayout (const BusesLayout& l) const override
    {
        if (syncing) return true;   // the device's own, already settled
        std::vector<int> in, out;
        for (const auto& s : l.inputBuses) in.push_back (s.size());
        for (const auto& s : l.outputBuses) out.push_back (s.size());
        return own->canApplyBuses (in, out);
    }
    // JUCE's side set (its graph, a caller still on JUCE's): the device takes it as settled.
    void processorLayoutsChanged() override
    {
        if (syncing) return;
        held->takeLayout (layoutOf (getBusesLayout()));
    }
    // Room for a block's MIDI (the graph's, from its busiest stretch, made before it plays):
    // what it is handed and what it adds fit without asking for memory (0193, layer 5).
    void makeMidiRoom (int bytes)
    {
        room = std::max (room, bytes);
        midi.ensureSize ((std::size_t) std::max (8192, room));
    }
    std::size_t midiRoom() const { return midi.bytes().capacity(); }
    void releaseResources() override { held->releaseResources(); }
    void reset() override { held->reset(); }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { play (b, m, false); }
    // Bypassed: a plug-in's own way, if it has one; else as any processor (as JUCE's hosting).
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { play (b, m, true); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass; }
    void setNonRealtime (bool offline) noexcept override
    {
        AudioPluginInstance::setNonRealtime (offline);
        held->setNonRealtime (offline);
    }

    void play (juce::AudioBuffer<float>& b, juce::MidiBuffer& m, bool bypassed)
    {
        // JUCE's samples, not copied; read without unmarking them cleared.
        const bool wasClear = b.hasBeenCleared();
        audio.setDataToReferTo (const_cast<float* const*> (b.getArrayOfReadPointers()), b.getNumChannels(), b.getNumSamples());
        if (wasClear) audio.clear();
        midi.setBytes (m.data.begin(), (std::size_t) m.data.size());
        lendPlayHead();
        if (bypassed) held->processBlockBypassed (audio, midi);
        else held->processBlock (audio, midi);
        if (! audio.hasBeenCleared()) b.setNotClear();
        else if (! wasClear) b.clear();
        m.data.clearQuick();
        m.data.addArray (midi.bytes().data(), (int) midi.bytes().size());
    }

    // Played by Kalibre's own graph straight on Kalibre's own buffers (0199, layer 3): no
    // JUCE buffer between. Bypassed as JUCE's graph would: a plug-in's own way, if it has
    // one; else as any JUCE processor (the outputs past the main input's channels silent).
    void playOwn (kf::audio::Buffer<float>& b, kf::midi::Buffer& m, bool bypassed)
    {
        lendPlayHead();
        if (bypassed) held->processBlockBypassed (b, m);
        else held->processBlock (b, m);
    }

    // The device given this holder's play head, for a block played on it straight (TimedPlugin's, apart).
    void lendPlayHead() { own->setPlayHead (getPlayHead() != nullptr ? &head : nullptr); }

    double getTailLengthSeconds() const override { return own->getTailLengthSeconds(); }
    bool acceptsMidi() const override { return own->acceptsMidi(); }
    bool producesMidi() const override { return own->producesMidi(); }
    bool isMidiEffect() const override { return own->isMidiEffect(); }
    juce::AudioProcessorEditor* createEditor() override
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
    bool hasEditor() const override
    {
        if (plugin != nullptr) return plugin->hasWindow();
        return panels().count (std::type_index (typeid (*own))) > 0;
    }
    int getNumPrograms() override { return own->getNumPrograms(); }
    int getCurrentProgram() override { return own->getCurrentProgram(); }
    void setCurrentProgram (int i) override { own->setCurrentProgram (i); }
    const juce::String getProgramName (int i) override { return toJuce (own->getProgramName (i)); }
    // The stand-in JUCE sees for one of its parameters (its panel's knobs are JUCE's still).
    juce::RangedAudioParameter* heldOf (const kf::audio::Parameter& p)
    {
        for (auto* q : getParameters())
            if (kfParameterOf (q) == &p) return dynamic_cast<juce::RangedAudioParameter*> (q);
        return nullptr;
    }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& out) override
    {
        const auto state = own->getState();
        out.replaceAll (state.data(), state.size());
    }
    void setStateInformation (const void* data, int size) override
    {
        own->setState (static_cast<const std::uint8_t*> (data), (std::size_t) std::max (0, size));
    }

private:
    std::unique_ptr<DeviceInstance> owned;   // its own, unless borrowed (destroyed after the rest)
    DeviceInstance* held;
    kf::audio::Processor* own;
    kf::plugins::Plugin* plugin;   // a hosted plug-in's extras
    bool syncing = false;   // JUCE's side being set to the device's
    juce::AudioProcessorParameter* bypass = nullptr;
    bool gone = false;   // let go of its device (letGo)
    std::unique_ptr<juce::AudioProcessorParameter> bypassApart;   // its bypass when not among its parameters (an AU's)

    // A hosted plug-in's parameters: in its own groups, each as JUCE's hosting gives one;
    // its bypass, among them or apart.
    void pluginParameters()
    {
        juce::AudioProcessorParameterGroup tree;
        fill (tree, plugin->parameterTree());
        setHostedParameterTree (std::move (tree));
        bypass = nullptr;
        bypassApart.reset();
        if (auto* b = plugin->getBypassParameter())
        {
            for (auto* q : getParameters()) if (kfParameterOf (q) == b) bypass = q;
            if (bypass == nullptr) { bypassApart = std::make_unique<HeldPluginParameter> (*b); bypass = bypassApart.get(); }
        }
    }

    // A plug-in's groups, as JUCE's: each parameter a stand-in, in the very same place.
    static void fill (juce::AudioProcessorParameterGroup& to, const kf::plugins::ParameterGroup& from)
    {
        for (auto& n : from.children)
        {
            if (n.parameter != nullptr) to.addChild (std::unique_ptr<juce::AudioProcessorParameter> (std::make_unique<HeldPluginParameter> (*n.parameter)));
            if (n.group != nullptr)
            {
                auto g = std::make_unique<juce::AudioProcessorParameterGroup> (toJuce (n.group->id), toJuce (n.group->name), toJuce (n.group->separator));
                fill (*g, *n.group);
                to.addChild (std::move (g));
            }
        }
    }
    kf::audio::Buffer<float> audio;
    kf::midi::Buffer midi;
    int room = 0;

    static std::map<std::type_index, std::function<juce::AudioProcessorEditor* (OwnProcessor&)>>& panels()
    {
        static std::map<std::type_index, std::function<juce::AudioProcessorEditor* (OwnProcessor&)>> all;
        return all;
    }

    // JUCE's play head, as Kalibre's: asked only when the device asks.
    struct Head : kf::audio::PlayHead
    {
        const OwnProcessor& o;
        explicit Head (const OwnProcessor& h) : o (h) {}
        std::optional<kf::audio::Position> getPosition() const override
        {
            auto* theirs = o.getPlayHead();
            if (theirs == nullptr) return std::nullopt;
            const auto info = theirs->getPosition();
            if (! info) return std::nullopt;
            kf::audio::Position p;
            p.playing = info->getIsPlaying();
            p.recording = info->getIsRecording();
            p.looping = info->getIsLooping();
            if (auto v = info->getBpm()) p.bpm = *v;
            if (auto v = info->getPpqPosition()) p.ppq = *v;
            if (auto v = info->getTimeInSeconds()) p.seconds = *v;
            if (auto v = info->getTimeInSamples()) p.samples = *v;
            if (auto v = info->getTimeSignature()) p.metre = kf::audio::Position::Metre { v->numerator, v->denominator };
            if (auto v = info->getLoopPoints()) p.loop = kf::audio::Position::Loop { v->ppqStart, v->ppqEnd };
            if (auto v = info->getPpqPositionOfLastBarStart()) p.barStartPpq = *v;
            if (auto v = info->getBarCount()) p.barCount = *v;
            if (auto v = info->getHostTimeNs()) p.hostTimeNs = *v;
            return p;
        }
    } head { *this };

    static juce::AudioChannelSet setOf (int n)
    {
        return n == 0 ? juce::AudioChannelSet::disabled()
             : n == 1 ? juce::AudioChannelSet::mono() : n == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (n);
    }
    static BusesProperties busesFor (const DeviceInstance& d)
    {
        BusesProperties p;
        for (bool input : { true, false })
            for (int i = 0; i < d.getBusCount (input); ++i)
            {
                auto* b = d.getBus (input, i);
                p.addBus (input, toJuce (b->getName()), setOf (b->getDefaultChannels()), b->isEnabledByDefault());
            }
        return p;
    }
    static DeviceInstance::Layout layoutOf (const BusesLayout& l)
    {
        DeviceInstance::Layout d;
        for (auto& s : l.inputBuses) d.inputs.push_back (s.size());
        for (auto& s : l.outputBuses) d.outputs.push_back (s.size());
        return d;
    }
    // JUCE's sets made the device's (each the same set it had, if it has as many channels).
    void syncFromDevice()
    {
        const auto want = held->getBusesLayout();
        if (layoutOf (getBusesLayout()) == want) return;
        BusesLayout l = getBusesLayout();
        for (int i = 0; i < l.inputBuses.size(); ++i)
            if (l.inputBuses[i].size() != want.inputs[(size_t) i])
                l.inputBuses.getReference (i) = want.inputs[(size_t) i] > 0 && getBus (true, i)->getLastEnabledLayout().size() == want.inputs[(size_t) i]
                                                    ? getBus (true, i)->getLastEnabledLayout() : setOf (want.inputs[(size_t) i]);
        for (int i = 0; i < l.outputBuses.size(); ++i)
            if (l.outputBuses[i].size() != want.outputs[(size_t) i])
                l.outputBuses.getReference (i) = want.outputs[(size_t) i] > 0 && getBus (false, i)->getLastEnabledLayout().size() == want.outputs[(size_t) i]
                                                     ? getBus (false, i)->getLastEnabledLayout() : setOf (want.outputs[(size_t) i]);
        syncing = true;
        setBusesLayout (l);
        syncing = false;
    }
    // The device's changes, told to JUCE's listeners (its parameters' come through their stand-ins).
    void audioProcessorParameterChanged (DeviceInstance*, int, float) override {}
    void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails& d) override
    {
        if (d.latencyChanged) { setLatencySamples (held->getLatencySamples()); return; }
        updateHostDisplay (ChangeDetails().withProgramChanged (d.programChanged)
                                          .withParameterInfoChanged (d.parameterInfoChanged)
                                          .withNonParameterStateChanged (d.nonParameterStateChanged));
    }
};

// A device's window, if JUCE's face for it has one open (until windows are Kalibre's own).
inline juce::AudioProcessorEditor* activeEditorOf (DeviceInstance* d) noexcept
{
    auto* face = d != nullptr ? d->juceFaceIfMade() : nullptr;
    return face != nullptr ? face->getActiveEditor() : nullptr;
}

// The device of Kalibre's own a JUCE processor holds, if it's one and of this kind.
template <typename T>
T* kfOf (juce::AudioProcessor* p) noexcept
{
    if (auto* o = dynamic_cast<OwnProcessor*> (p)) return dynamic_cast<T*> (&o->get());
    return nullptr;
}

} // namespace kal
