// JUCE's hosting of a plug-in played in a plug-in apart's helper, when a test that started
// the helper asked for it (0199 layer 7, piece 5c, step 7: the test program's own, out of
// Kalibre, until piece 8 takes the tests off JUCE). The helper is this program again: it
// finds this through PluginApart::otherPlayedForTests, set as the program starts. Its info
// and layouts go to Kalibre on the same wire, byte for byte as before.
#pragma once

#include "BuiltFor.h"
#include "Messages.h"
#include "PluginApart.h"
#include "OwnTypesJuce.h"
#include "EditorsJuce.h"
#include "PluginApartPlayed.h"
#include "PluginApartWindow.h"
#include "PluginManager.h"
#include "AraHost.h"
#include "JuceAra.h"
#include "JuceEditors.h"
#include "OwnTypes.h"
#include "OwnPlugins.h"
#include "UiJuce.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace kal::testing
{
using namespace juce;

inline void writeLayout (kf::OutputStream& o, const AudioProcessor::BusesLayout& l)
{
    for (auto* sets : { &l.inputBuses, &l.outputBuses })
    {
        o.writeInt (sets->size());
        for (auto& set : *sets) { o.writeString (set.getSpeakerArrangementAsString()); o.writeInt (set.size()); }
    }
}

inline AudioProcessor::BusesLayout readLayout (kf::InputStream& in)
{
    AudioProcessor::BusesLayout l;
    for (auto* sets : { &l.inputBuses, &l.outputBuses })
    {
        const int n = in.readInt();
        for (int b = 0; b < n; ++b)
        {
            const auto arrangement = toJuce (in.readString());
            const int channels = in.readInt();
            auto set = channels == 0 ? AudioChannelSet::disabled() : AudioChannelSet::fromAbbreviatedString (arrangement);
            // Kalibre's side gives the plug-in's own arrangement for that count if it has one;
            // else JUCE's usual set for it (as JUCE's view of a device of Kalibre's own gave it).
            if (set.size() != channels)
                set = channels == 1 ? AudioChannelSet::mono() : channels == 2 ? AudioChannelSet::stereo()
                                                                              : AudioChannelSet::discreteChannels (channels);
            sets->add (set);
        }
    }
    return l;
}

inline void writeInfo (kf::OutputStream& o, AudioPluginInstance& p, int parameterCount)
{
    o.writeString (p.getName());
    if (auto xml = p.getPluginDescription().createXml()) o.writeString (xml->toString());
    else o.writeString ({});
    for (bool input : { true, false })
    {
        const int n = p.getBusCount (input);
        o.writeInt (n);
        for (int b = 0; b < n; ++b)
        {
            // Each bus as it's made (its default layout, never "disabled"), then the layout it has now.
            auto* bus = p.getBus (input, b);
            o.writeString (bus->getName());
            o.writeString (bus->getDefaultLayout().getSpeakerArrangementAsString());
            o.writeInt (bus->getDefaultLayout().size());
            o.writeBool (bus->isEnabledByDefault());
        }
    }
    writeLayout (o, p.getBusesLayout());
    o.writeBool (p.acceptsMidi());
    o.writeBool (p.producesMidi());
    o.writeBool (p.isMidiEffect());
    o.writeDouble (p.getTailLengthSeconds());
    o.writeInt (p.getLatencySamples());
    o.writeInt (p.getNumPrograms());
    o.writeInt (p.getCurrentProgram());
    for (int i = 0; i < p.getNumPrograms(); ++i) o.writeString (p.getProgramName (i));
    o.writeInt (parameterCount);
    auto& params = p.getParameters();
    for (int i = 0; i < parameterCount; ++i)
    {
        auto* q = params[i];
        auto* hosted = dynamic_cast<HostedAudioProcessorParameter*> (q);
        o.writeString (hosted != nullptr ? hosted->getParameterID() : kf::String (i));
        o.writeString (q->getName (1024));
        o.writeString (q->getLabel());
        o.writeFloat (q->getDefaultValue());
        o.writeFloat (q->getValue());
        o.writeInt (q->getNumSteps());
        o.writeBool (q->isDiscrete());
        o.writeBool (q->isBoolean());
        o.writeBool (q->isAutomatable());
        o.writeBool (q->isMetaParameter());
        o.writeBool (q->isOrientationInverted());
        o.writeInt ((int) q->getCategory());
    }
    o.writeBool (p.hasEditor());   // JUCE's hosting, a test's: its own answer
    o.writeBool (false);           // and not Kalibre's own hosting
}

// JUCE's hosting's editor in a plug-in apart's helper's window, as JUCE's part (uikf::Foreign):
// the helper held it itself until 0199 layer 7, piece 6, step 5d; the tests' own now.
struct JuceEditorShown final : apartwindow::Host::Other, private juce::ComponentListener
{
    explicit JuceEditorShown (juce::Component* e) : editor (e), part (*e)
    {
        editor->addComponentListener (this);
        editor->setVisible (true);
        follow();
    }
    ~JuceEditorShown() override { editor->removeComponentListener (this); }
    kf::ui::View& view() override { return part; }
    bool resizable() override { return editors::isResizable (*editor); }
    std::optional<editors::Limits> limits() override { return editors::limitsOf (*editor); }
    void setSize (kf::draw::IntRect& want) override
    {
        editors::checkSize (*editor, want);
        editor->setBounds (0, 0, want.getWidth(), want.getHeight());
        follow();
    }
    void setScale (float s) override { editors::setScaleFactor (*editor, s); }
    void forget() override { part.forget(); }
    void follow() { part.setBounds (kf::draw::Rect { 0, 0, (float) editor->getWidth(), (float) editor->getHeight() }); }
    void componentMovedOrResized (juce::Component& c, bool, bool wasResized) override
    {
        if (&c != editor.get() || ! wasResized) return;
        follow();
        if (resizedItself) resizedItself();
    }
    editors::AnyOwned editor;
    uikf::Foreign part;   // after the editor: goes first
};

struct JucePlayed final : apartplayed::Played, private juce::AudioProcessorListener
{
    explicit JucePlayed (std::unique_ptr<AudioPluginInstance> p) : plugin (std::move (p))
    {
        plugin->addListener (this);
        plugin->setPlayHead (&head);
    }
    ~JucePlayed() override { plugin->removeListener (this); }

    kf::String name() const override { return plugin->getName(); }
    int parameters() const override { return plugin->getParameters().size(); }
    float value (int i) const override { return plugin->getParameters()[i]->getValue(); }
    void setValue (int i, float v) override { plugin->getParameters()[i]->setValue (v); }
    kf::String text (int i, float v) const override { return plugin->getParameters()[i]->getText (v, 1024); }
    float valueForText (int i, const kf::String& t) const override { return plugin->getParameters()[i]->getValueForText (toJuce (t)); }
    void writeInfo (kf::OutputStream& o, int parameterCount) override { testing::writeInfo (o, *plugin, parameterCount); }
    void setPlayHead (const kf::audio::PlayHead* h) override { head.own = h; }
    void setNonRealtime (bool b) override { plugin->setNonRealtime (b); }
    void setRateAndBufferSizeDetails (double r, int b) override { plugin->setRateAndBufferSizeDetails (r, b); }
    void prepareToPlay (double r, int b) override { midi.ensureSize (8192); plugin->prepareToPlay (r, b); }
    void releaseResources() override { plugin->releaseResources(); }
    void reset() override { plugin->reset(); }
    int latency() const override { return plugin->getLatencySamples(); }
    std::vector<std::uint8_t> state() override
    {
        juce::MemoryBlock m;   // JUCE's, as the plug-in gives it
        plugin->getStateInformation (m);
        const auto* d = static_cast<const std::uint8_t*> (m.getData());
        return { d, d + m.getSize() };
    }
    void setState (const std::string& s) override { plugin->setStateInformation (s.data(), (int) s.size()); }
    bool checkLayout (kf::InputStream& in) override { return plugin->checkBusesLayoutSupported (readLayout (in)); }
    bool setLayout (kf::InputStream& in) override { return plugin->setBusesLayout (readLayout (in)); }
    std::unique_ptr<apartwindow::Host> openWindow (wire::Window& w) override { return apartwindow::Host::open ([p = plugin.get()] () -> std::unique_ptr<apartwindow::Host::Other> { return std::make_unique<JuceEditorShown> (editors::open (*p)); }, w); }
    std::unique_ptr<AraSession> startAra (const std::string& archive, std::function<void (std::function<void()>)> whileStopped) override
    {
        return startJuceAra (*plugin, archive, {}, std::move (whileStopped));
    }
    void setProgram (int i) override { plugin->setCurrentProgram (i); }
    void process (float* const* channels, int count, int samples, kf::midi::Buffer& m) override
    {
        view.setDataToReferTo (const_cast<float**> (channels), count, samples);
        midi.data.clearQuick();
        midi.data.addArray (m.bytes().data(), (int) m.bytes().size());   // the same bytes, JUCE's layout
        plugin->processBlock (view, midi);
        m.setBytes (midi.data.begin(), (std::size_t) midi.data.size());
    }

    std::unique_ptr<AudioPluginInstance> plugin;

private:
    AudioBuffer<float> view;
    MidiBuffer midi;
    // Kalibre's play head, as JUCE's.
    struct Head : AudioPlayHead
    {
        const kf::audio::PlayHead* own = nullptr;
        Optional<PositionInfo> getPosition() const override
        {
            const auto o = own != nullptr ? own->getPosition() : std::nullopt;
            if (! o) return {};
            PositionInfo p;
            p.setIsPlaying (o->playing); p.setIsRecording (o->recording); p.setIsLooping (o->looping);
            if (o->bpm) p.setBpm (*o->bpm);
            if (o->ppq) p.setPpqPosition (*o->ppq);
            if (o->barStartPpq) p.setPpqPositionOfLastBarStart (*o->barStartPpq);
            if (o->seconds) p.setTimeInSeconds (*o->seconds);
            if (o->samples) p.setTimeInSamples (*o->samples);
            if (o->metre) p.setTimeSignature (TimeSignature { o->metre->numerator, o->metre->denominator });
            if (o->loop) p.setLoopPoints (LoopPoints { o->loop->ppqStart, o->loop->ppqEnd });
            if (o->hostTimeNs) p.setHostTimeNs (*o->hostTimeNs);
            return p;
        }
    } head;

    void audioProcessorParameterChanged (AudioProcessor*, int index, float v) override { if (changed) changed (index, v); }
    void audioProcessorChanged (AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (AudioProcessor*, int index) override { if (gestured) gestured (index); }
    void audioProcessorParameterChangeGestureEnd (AudioProcessor*, int index) override { if (gestured) gestured (index); }
};


// JUCE's hosting, handed in by the test program as it starts (TestPlugins.cpp's
// installTestFormats), for the tests that compare Kalibre's with it.
using JuceHosting = std::function<std::unique_ptr<juce::AudioPluginInstance> (const kf::plugins::Description&, double sampleRate,
                                                                                int blockSize, kf::String& error)>;
inline JuceHosting& juceHosting()
{
    static JuceHosting h;
    return h;
}
inline void setJuceHosting (JuceHosting h)
{
    PluginManager::juceToCompareForTests() = h != nullptr;
    juceHosting() = std::move (h);
}
// JUCE's hosting of one, when a test asked for JUCE's for its format and it isn't to be
// apart (PluginManager::juceAskedFor): null otherwise.
inline std::unique_ptr<juce::AudioPluginInstance> juceIfAsked (PluginManager& pm, const PluginRef& ref, double rate, int block,
                                                               kf::String& error)
{
    kf::plugins::Description d;
    if (! juceHosting() || ! pm.juceAskedFor (ref) || ! PluginManager::descriptionFor (ref, d)) return nullptr;
    return juceHosting() (d, rate, block, error);
}

// In a plug-in's helper (this program again), JUCE's hosting needs JUCE's messages (a
// plug-in's latency changed, passed on). Since piece 7 the helper runs on Kalibre's own
// loop and starts no JUCE: on the Mac and Windows JUCE's messages still come through the
// system's loop under both, but on Linux JUCE keeps its own queue, which nothing ran
// (Build 907: JUCE's apart said a latency of 0 where Kalibre's said 300). So JUCE is
// started there, and on Linux a timer runs what waits in JUCE's queue. The tests' only.
#if KF_LINUX
struct JuceMessagesRun final : kf::Timer
{
    void timerCallback() override { juce::MessageManager::getInstance()->runDispatchLoopUntil (0); }
};
#endif
inline void juceMessagesInHelper()
{
    if (! PluginApart::inHelper()) return;
    static const bool started = []
    {
        juce::MessageManager::getInstance();
       #if KF_LINUX
        static JuceMessagesRun run;
        run.startTimer (1);
       #endif
        return true;
    }();
    (void) started;
}

inline const bool jucePlayedKnown = []
{
    PluginApart::otherPlayedForTests() = [] (PluginManager& pm, const PluginRef& ref, double rate, int block, kf::String& error)
        -> std::unique_ptr<apartplayed::Played>
    {
        if (pm.juceAskedFor (ref)) juceMessagesInHelper();
        if (auto j = juceIfAsked (pm, ref, rate, block, error)) return std::make_unique<JucePlayed> (std::move (j));
        return nullptr;
    };
    return true;
}();
} // namespace kal::testing
