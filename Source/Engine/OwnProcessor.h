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

#include "OwnTypes.h"
#include "Processor.h"

#include <algorithm>
#include <memory>

namespace kal
{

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
        own.addListener (&fromOwn);
        addListener (&fromJuce);
    }
    ~HeldParameter() override { own.removeListener (&fromOwn); removeListener (&fromJuce); }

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
    // A change on its way across, on this thread: not sent back (another thread's isn't hidden).
    struct Crossing
    {
        const HeldParameter* was;
        static const HeldParameter*& now() { static thread_local const HeldParameter* c = nullptr; return c; }
        explicit Crossing (const HeldParameter& h) : was (now()) { now() = &h; }
        ~Crossing() { now() = was; }
    };
    bool crossing() const { return Crossing::now() == this; }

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

    // Kalibre's side changed: JUCE's listeners told.
    struct FromOwn : kf::audio::Parameter::Listener
    {
        HeldParameter& h;
        explicit FromOwn (HeldParameter& o) : h (o) {}
        void parameterValueChanged (int, float v) override
        {
            if (h.crossing()) return;
            Crossing c (h);
            h.sendValueChangedMessageToListeners (v);
        }
        void parameterGestureChanged (int, bool starting) override
        {
            if (h.crossing()) return;
            Crossing c (h);
            if (starting) h.beginChangeGesture(); else h.endChangeGesture();
        }
    } fromOwn { *this };

    // JUCE's side changed (a host, automation): Kalibre's listeners told.
    struct FromJuce : juce::AudioProcessorParameter::Listener
    {
        HeldParameter& h;
        explicit FromJuce (HeldParameter& o) : h (o) {}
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

// The parameter of Kalibre's own a JUCE one stands for, if it's one.
inline kf::audio::Parameter* kfParameterOf (juce::AudioProcessorParameter* p) noexcept
{
    auto* held = dynamic_cast<HeldParameter*> (p);
    return held != nullptr ? &held->get() : nullptr;
}

class OwnProcessor : public juce::AudioPluginInstance
{
public:
    explicit OwnProcessor (std::unique_ptr<kf::audio::Processor> p)
        : AudioPluginInstance (busesFor (p->layout())), own (std::move (p))
    {
        tellBuses();
        setLatencySamples (own->getLatencySamples());
        own->latencyChanged = [this] { setLatencySamples (own->getLatencySamples()); };
        own->stateChanged = [this] (kf::audio::Processor::Changed c)
        {
            updateHostDisplay (c == kf::audio::Processor::Changed::all ? ChangeDetails().withProgramChanged (true)
                                                                       : ChangeDetails().withNonParameterStateChanged (true));
        };
        for (auto* p : own->getParameters()) addHostedParameter (std::make_unique<HeldParameter> (*p));
    }
    ~OwnProcessor() override
    {
        own->latencyChanged = nullptr;
        own->stateChanged = nullptr;
        // The stand-ins go first, while the parameters they stand for are still here.
        setHostedParameterTree ({});
    }

    kf::audio::Processor& get() noexcept { return *own; }
    const kf::audio::Processor& get() const noexcept { return *own; }

    const juce::String getName() const override { return toJuce (own->getName()); }
    // A device of Kalibre's own, as the plug-in list knows it.
    void fillInPluginDescription (juce::PluginDescription& d) const override
    {
        const auto said = own->describe();
        d.name = getName();
        d.pluginFormatName = "Kalibre";
        d.manufacturerName = toJuce (said.manufacturer);
        d.fileOrIdentifier = toJuce (said.identifier);
        d.category = toJuce (said.category);
        d.isInstrument = said.instrument;
        d.descriptiveName = toJuce (said.descriptiveName);
        d.numInputChannels = own->layout().inputs;
        d.numOutputChannels = own->layout().outputs;
    }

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
        tellBuses();
        own->prepareToPlay (rate, block);
    }
    // Which of its sets of channels are on, as asked for (a sidechain routed to it).
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        std::vector<int> in, out;
        for (const auto& s : l.inputBuses) in.push_back (s.size());
        for (const auto& s : l.outputBuses) out.push_back (s.size());
        return own->supportsBuses (in, out);
    }
    void processorLayoutsChanged() override { tellBuses(); }
    // Room for a block's MIDI (the graph's, from its busiest stretch, made before it plays):
    // what it is handed and what it adds fit without asking for memory (0193, layer 5).
    void makeMidiRoom (int bytes)
    {
        room = std::max (room, bytes);
        midi.ensureSize ((std::size_t) std::max (8192, room));
    }
    std::size_t midiRoom() const { return midi.bytes().capacity(); }
    void releaseResources() override { own->releaseResources(); }
    void reset() override { own->reset(); }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override
    {
        // JUCE's samples, not copied; read without unmarking them cleared.
        const bool wasClear = b.hasBeenCleared();
        audio.setDataToReferTo (const_cast<float* const*> (b.getArrayOfReadPointers()), b.getNumChannels(), b.getNumSamples());
        if (wasClear) audio.clear();
        midi.setBytes (m.data.begin(), (std::size_t) m.data.size());
        own->setPlayHead (getPlayHead() != nullptr ? &head : nullptr);
        own->processBlock (audio, midi);
        if (! audio.hasBeenCleared()) b.setNotClear();
        else if (! wasClear) b.clear();
        m.data.clearQuick();
        m.data.addArray (midi.bytes().data(), (int) midi.bytes().size());
    }

    double getTailLengthSeconds() const override { return own->getTailLengthSeconds(); }
    bool acceptsMidi() const override { return own->acceptsMidi(); }
    bool producesMidi() const override { return own->producesMidi(); }
    bool isMidiEffect() const override { return own->isMidiEffect(); }
    juce::AudioProcessorEditor* createEditor() override
    {
        auto found = panels().find (std::type_index (typeid (*own)));
        return found != panels().end() ? found->second (*this) : nullptr;
    }
    bool hasEditor() const override { return panels().count (std::type_index (typeid (*own))) > 0; }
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
    std::unique_ptr<kf::audio::Processor> own;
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
            return p;
        }
    } head { *this };

    static juce::AudioChannelSet setOf (int n)
    {
        return n == 1 ? juce::AudioChannelSet::mono() : n == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (n);
    }
    static BusesProperties busesFor (const kf::audio::Processor::Layout& l)
    {
        BusesProperties p;
        if (l.inputs > 0) p = p.withInput ("In", setOf (l.inputs));
        if (l.outputs > 0) p = p.withOutput ("Out", setOf (l.outputs));
        for (const auto& b : l.moreInputs) p = p.withInput (toJuce (b.name), setOf (b.channels), b.onAtFirst);
        for (const auto& b : l.moreOutputs) p = p.withOutput (toJuce (b.name), setOf (b.channels), b.onAtFirst);
        return p;
    }
    // Its sets' channels now (0 for one turned off), told to it.
    void tellBuses()
    {
        std::vector<int> in, out;
        for (int i = 0; i < getBusCount (true); ++i) in.push_back (getChannelCountOfBus (true, i));
        for (int i = 0; i < getBusCount (false); ++i) out.push_back (getChannelCountOfBus (false, i));
        own->setBuses (std::move (in), std::move (out));
    }
};

// The device of Kalibre's own a JUCE processor holds, if it's one and of this kind.
template <typename T>
T* kfOf (juce::AudioProcessor* p) noexcept
{
    if (auto* o = dynamic_cast<OwnProcessor*> (p)) return dynamic_cast<T*> (&o->get());
    return nullptr;
}

} // namespace kal
