// kal::DeviceInstance, Kalibre's own device type (0199 layer 7, piece 5c, step 4), against
// JUCE's processor (a kf processor held for JUCE, OwnProcessor, which uses JUCE's own
// rules for its buses and listeners): every answer the same. JUCE's answers kept in
// Tests/App/References/device/ (0199 layer 7, piece 8, step d), asked again while JUCE is here.

#include "Check.h"
#include "DeviceInstance.h"
#include "References.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "OwnProcessor.h"
 #include <juce_audio_processors/juce_audio_processors.h>
#endif

#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace refs = kal::testing::references;

namespace
{
// A device with rules for its sets, as plug-ins have.
struct Ruled final : public kf::audio::Processor
{
    enum class Rule { any, sameInOut, stereoOrOff, monoOrStereoMain, oppositeEqual, allSame, mainOnlyOddAux };
    Rule rule;
    Layout made;
    bool locked = false;   // takes no change now (canApplyBuses), though it could play it
    Ruled (Rule r, Layout l) : rule (r), made (std::move (l)) {}
    kf::String getName() const override { return "Ruled"; }
    Layout layout() const override { return made; }
    bool supportsBuses (const std::vector<int>& in, const std::vector<int>& out) const override
    {
        auto at = [] (const std::vector<int>& v, size_t i) { return i < v.size() ? v[i] : 0; };
        switch (rule)
        {
            case Rule::any: return true;
            case Rule::sameInOut: return at (in, 0) == at (out, 0);
            case Rule::stereoOrOff:
                for (auto* v : { &in, &out }) for (int c : *v) if (c != 0 && c != 2) return false;
                return true;
            case Rule::monoOrStereoMain:
                if (at (out, 0) < 1 || at (out, 0) > 2) return false;
                for (size_t i = 1; i < out.size(); ++i) if (out[i] != 0 && out[i] != at (out, 0)) return false;
                return true;
            case Rule::oppositeEqual:
                for (size_t i = 0; i < std::max (in.size(), out.size()); ++i)
                    if (i < in.size() && i < out.size() && in[i] != out[i]) return false;
                return true;
            case Rule::allSame:
            {
                int first = -1;
                for (auto* v : { &in, &out }) for (int c : *v) { if (first < 0) first = c; else if (c != first) return false; }
                return true;
            }
            case Rule::mainOnlyOddAux:
                for (size_t i = 1; i < out.size(); ++i) if (out[i] != 0 && out[i] % 2 == 0) return false;
                return at (out, 0) > 0;
        }
        return true;
    }
    bool canApplyBuses (const std::vector<int>& in, const std::vector<int>& out) const override
    {
        return ! locked && supportsBuses (in, out);
    }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
};

using Rule = Ruled::Rule;
using Layout = kf::audio::Processor::Layout;

std::string said (const kal::DeviceInstance::Layout& l)
{
    std::string s = "in";
    for (int c : l.inputs) s += " " + std::to_string (c);
    s += " / out";
    for (int c : l.outputs) s += " " + std::to_string (c);
    return s;
}

// Everything each side says about its sets, in one line.
std::string everything (kal::DeviceInstance& d)
{
    std::string s = said (d.getBusesLayout());
    for (bool in : { true, false })
        for (int i = 0; i < d.getBusCount (in); ++i)
        {
            auto* b = d.getBus (in, i);
            s += " [" + b->getName().toStdString() + " " + std::to_string (b->getNumberOfChannels()) + (b->isEnabled() ? " on" : " off")
               + " made " + std::to_string (b->getDefaultChannels()) + (b->isEnabledByDefault() ? " on" : " off")
               + " last " + std::to_string (b->getLastEnabledChannels())
               + " at " + std::to_string (d.getChannelIndexInProcessBlockBuffer (in, i, 0)) + "]";
        }
    s += " totals " + std::to_string (d.getTotalNumInputChannels()) + " " + std::to_string (d.getTotalNumOutputChannels())
       + " main " + std::to_string (d.getMainBusNumInputChannels()) + " " + std::to_string (d.getMainBusNumOutputChannels());
    const auto& p = d.get();
    s += " told";
    for (int c : p.inputBuses()) s += " " + std::to_string (c);
    s += " /";
    for (int c : p.outputBuses()) s += " " + std::to_string (c);
    return s;
}

#if KALIBRE_TESTS_ASK_JUCE
juce::AudioChannelSet setOf (int n)
{
    return n == 0 ? juce::AudioChannelSet::disabled()
         : n == 1 ? juce::AudioChannelSet::mono() : n == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (n);
}

kal::DeviceInstance::Layout layoutOf (const juce::AudioProcessor& p)
{
    kal::DeviceInstance::Layout l;
    for (int i = 0; i < p.getBusCount (true); ++i) l.inputs.push_back (p.getChannelCountOfBus (true, i));
    for (int i = 0; i < p.getBusCount (false); ++i) l.outputs.push_back (p.getChannelCountOfBus (false, i));
    return l;
}

std::string everything (kal::OwnProcessor& j)
{
    std::string s = said (layoutOf (j));
    for (bool in : { true, false })
        for (int i = 0; i < j.getBusCount (in); ++i)
        {
            auto* b = j.getBus (in, i);
            s += " [" + b->getName().toStdString() + " " + std::to_string (b->getNumberOfChannels()) + (b->isEnabled() ? " on" : " off")
               + " made " + std::to_string (b->getDefaultLayout().size()) + (b->isEnabledByDefault() ? " on" : " off")
               + " last " + std::to_string (b->getLastEnabledLayout().size())
               + " at " + std::to_string (j.getChannelIndexInProcessBlockBuffer (in, i, 0)) + "]";
        }
    s += " totals " + std::to_string (j.getTotalNumInputChannels()) + " " + std::to_string (j.getTotalNumOutputChannels())
       + " main " + std::to_string (j.getMainBusNumInputChannels()) + " " + std::to_string (j.getMainBusNumOutputChannels());
    const auto& p = j.get();
    s += " told";
    for (int c : p.inputBuses()) s += " " + std::to_string (c);
    s += " /";
    for (int c : p.outputBuses()) s += " " + std::to_string (c);
    return s;
}

juce::AudioProcessor::BusesLayout juceLayout (const kal::DeviceInstance::Layout& l)
{
    juce::AudioProcessor::BusesLayout j;
    for (int c : l.inputs) j.inputBuses.add (setOf (c));
    for (int c : l.outputs) j.outputBuses.add (setOf (c));
    return j;
}
// The steps of the sets' test, played on either side: what each is asked, the same by both.
bool enable (kal::OwnProcessor& j, bool in, int i, bool on) { return j.getBus (in, i)->enable (on); }
kal::DeviceInstance::Layout layoutNow (kal::OwnProcessor& j) { return layoutOf (j); }
bool setLayout (kal::OwnProcessor& j, const kal::DeviceInstance::Layout& l) { return j.setBusesLayout (juceLayout (l)); }
bool supported (kal::OwnProcessor& j, const kal::DeviceInstance::Layout& l) { return j.checkBusesLayoutSupported (juceLayout (l)); }
#endif
bool enable (kal::DeviceInstance& d, bool in, int i, bool on) { return d.getBus (in, i)->enable (on); }
kal::DeviceInstance::Layout layoutNow (kal::DeviceInstance& d) { return d.getBusesLayout(); }
bool setLayout (kal::DeviceInstance& d, const kal::DeviceInstance::Layout& l) { return d.setBusesLayout (l); }
bool supported (kal::DeviceInstance& d, const kal::DeviceInstance::Layout& l) { return d.checkBusesLayoutSupported (l); }

} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own device type keeps a device's sets of channels by JUCE's rules: made, turned on and off, set, asked, the main sets from inside it, under every kind of rule")
{
    struct Kind { const char* name; Rule rule; Layout layout; };
    auto layout = [] (int in, int out, std::vector<int> moreIn, std::vector<int> moreOut, bool inOn = true, bool outOn = true,
                      std::vector<bool> moreInOn = {}, std::vector<bool> moreOutOn = {})
    {
        Layout l;
        l.inputs = in; l.outputs = out; l.inputOnAtFirst = inOn; l.outputOnAtFirst = outOn;
        l.inputName = "Main In"; l.outputName = "Main Out";
        for (size_t i = 0; i < moreIn.size(); ++i) l.moreInputs.push_back ({ "Side " + kf::String ((int) i), moreIn[i], i < moreInOn.size() && moreInOn[i] });
        for (size_t i = 0; i < moreOut.size(); ++i) l.moreOutputs.push_back ({ "Aux " + kf::String ((int) i), moreOut[i], i < moreOutOn.size() && moreOutOn[i] });
        return l;
    };
    const std::vector<Kind> kinds {
        { "any, an instrument with aux outputs", Rule::any, layout (0, 2, {}, { 2, 2, 1 }) },
        { "any, an effect with a sidechain", Rule::any, layout (2, 2, { 2 }, {}) },
        { "same in and out", Rule::sameInOut, layout (2, 2, { 1 }, { 2 }) },
        { "stereo or off", Rule::stereoOrOff, layout (2, 2, { 2, 2 }, { 2 }, true, true, { true }) },
        { "mono or stereo main, auxes like it", Rule::monoOrStereoMain, layout (0, 2, {}, { 2, 2, 2 }) },
        { "each side's set equal to the other's", Rule::oppositeEqual, layout (2, 2, { 1, 2 }, { 1, 2 }) },
        { "all the same", Rule::allSame, layout (2, 2, { 2 }, { 2 }) },
        { "odd auxes only, main on", Rule::mainOnlyOddAux, layout (1, 2, {}, { 1, 3, 2 }, false) },
    };
    // Every answer, a line each, played on one side: the steps chosen by chance, the same
    // for both (as long as both answer the same, they're asked the same).
    auto played = [&] (auto& device, const Kind& kind)
    {
        std::vector<std::string> lines;
        auto& ruled = static_cast<Ruled&> (device.get());
        auto said = [&] (const std::string& what, bool answer) { lines.push_back (std::string (kind.name) + ", " + what + ": " + (answer ? "yes" : "no") + " " + everything (device)); };
        said ("as made", true);
        std::mt19937 random (1234);
        auto pick = [&] (int n) { return (int) (random() % (unsigned) n); };
        for (int step = 0; step < 300; ++step)
        {
            const int what = pick (6);
            if (step % 50 == 25) ruled.locked = ! ruled.locked;
            if (what <= 1)   // a set turned on or off
            {
                const bool in = pick (2) == 0;
                if (device.getBusCount (in) == 0) continue;
                const int i = pick (device.getBusCount (in));
                const bool on = pick (3) != 0;
                said ("set " + std::to_string (i) + (in ? " in " : " out ") + (on ? "on" : "off"), enable (device, in, i, on));
            }
            else if (what == 2 || what == 3)   // a whole layout set, or asked about
            {
                auto l = layoutNow (device);
                for (auto* v : { &l.inputs, &l.outputs }) for (auto& c : *v) c = pick (4) == 0 ? 0 : 1 + pick (3);
                if (what == 2) said ("layout " + ::said (l) + " set", setLayout (device, l));
                else said ("layout " + ::said (l) + " asked", supported (device, l));
            }
            else if (what == 4)   // a layout with the wrong number of sets, asked about
            {
                auto l = layoutNow (device);
                l.outputs.push_back (2);
                said ("too many sets asked", supported (device, l));
            }
            else   // its main sets from inside it, the others off
            {
                const int ins = pick (3), outs = 1 + pick (2);
                device.setPlayConfigDetails (ins, outs, 48000.0, 512);
                said ("main sets " + std::to_string (ins) + " " + std::to_string (outs), device.getSampleRate() == 48000.0);
            }
        }
        return lines;
    };
    std::vector<std::string> ours, juces;
    for (const auto& kind : kinds)
    {
        kal::DeviceInstance d (std::make_unique<Ruled> (kind.rule, kind.layout));
        for (auto& l : played (d, kind)) ours.push_back (l);
       #if KALIBRE_TESTS_ASK_JUCE
        kal::OwnProcessor j (std::make_unique<Ruled> (kind.rule, kind.layout));
        for (auto& l : played (j, kind)) juces.push_back (l);
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("device/sets.txt", juces);
    int live = 0;
    for (size_t i = 0; i < std::max (ours.size(), juces.size()); ++i)
        if (i >= ours.size() || i >= juces.size() || ours[i] != juces[i])
            if (++live <= 12) std::printf ("    Kalibre's %s\n    JUCE's    %s\n", i < ours.size() ? ours[i].c_str() : "(none)", i < juces.size() ? juces[i].c_str() : "(none)");
    CHECK_EQ (live, 0);
   #endif
    const int differ = refs::differingLines ("device/sets.txt", ours);
    std::printf ("  %d answers compared, %d differ\n", (int) ours.size(), differ);
    CHECK_EQ (differ, 0);
}

TEST ("stage 6 (0199, layer 7): Kalibre's own device type tells its listeners what JUCE's tells: a parameter's change and gestures, after the parameter's own, latency and settings changed")
{
    struct WithParams final : public kf::audio::Processor
    {
        WithParams()
        {
            addParameter (std::make_unique<kf::audio::ParameterFloat> ("gain", 1, "Gain", 0.0f, 1.0f, 0.5f));
            addParameter (std::make_unique<kf::audio::ParameterFloat> ("tone", 1, "Tone", 0.0f, 1.0f, 0.5f));
        }
        kf::String getName() const override { return "With Parameters"; }
        void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
    };
    std::vector<std::string> mine, theirs;
    struct Mine final : kal::DeviceInstance::Listener
    {
        std::vector<std::string>& log;
        explicit Mine (std::vector<std::string>& l) : log (l) {}
        void audioProcessorParameterChanged (kal::DeviceInstance*, int i, float v) override { log.push_back ("value " + std::to_string (i) + " " + std::to_string (v)); }
        void audioProcessorChanged (kal::DeviceInstance*, const kal::DeviceInstance::ChangeDetails& d) override
        {
            log.push_back (std::string ("changed") + (d.latencyChanged ? " latency" : "") + (d.parameterInfoChanged ? " parameters" : "")
                           + (d.programChanged ? " program" : "") + (d.nonParameterStateChanged ? " settings" : ""));
        }
        void audioProcessorParameterChangeGestureBegin (kal::DeviceInstance*, int i) override { log.push_back ("begin " + std::to_string (i)); }
        void audioProcessorParameterChangeGestureEnd (kal::DeviceInstance*, int i) override { log.push_back ("end " + std::to_string (i)); }
    } mineHeard (mine);
   #if KALIBRE_TESTS_ASK_JUCE
    struct Theirs final : juce::AudioProcessorListener
    {
        std::vector<std::string>& log;
        explicit Theirs (std::vector<std::string>& l) : log (l) {}
        void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float v) override { log.push_back ("value " + std::to_string (i) + " " + std::to_string (v)); }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override
        {
            log.push_back (std::string ("changed") + (d.latencyChanged ? " latency" : "") + (d.parameterInfoChanged ? " parameters" : "")
                           + (d.programChanged ? " program" : "") + (d.nonParameterStateChanged ? " settings" : ""));
        }
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int i) override { log.push_back ("begin " + std::to_string (i)); }
        void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int i) override { log.push_back ("end " + std::to_string (i)); }
    } theirsHeard (theirs);
   #endif
    // Each parameter's own listener, to see it's told first on both sides.
    struct First final : kf::audio::Parameter::Listener
    {
        std::vector<std::string>& log;
        explicit First (std::vector<std::string>& l) : log (l) {}
        void parameterValueChanged (int i, float) override { log.push_back ("its own " + std::to_string (i)); }
        void parameterGestureChanged (int, bool) override {}
    } mineFirst (mine), theirsFirst (theirs);

    kal::DeviceInstance d (std::make_unique<WithParams>());
    d.addListener (&mineHeard);
    d.getParameters()[1]->addListener (&mineFirst);
   #if KALIBRE_TESTS_ASK_JUCE
    kal::OwnProcessor j (std::make_unique<WithParams>());
    j.addListener (&theirsHeard);
    j.get().getParameters()[1]->addListener (&theirsFirst);
   #endif
    auto act = [] (kf::audio::Processor& p)
    {
        auto& ps = p.getParameters();
        ps[0]->beginChangeGesture();
        ps[0]->setValueNotifyingHost (0.25f);
        ps[0]->endChangeGesture();
        ps[1]->setValueNotifyingHost (0.75f);
        p.setLatencySamples (64);
        p.setLatencySamples (64);   // unchanged: not told again
        p.tellStateChanged (kf::audio::Processor::Changed::settings);
        p.tellStateChanged (kf::audio::Processor::Changed::all);
        p.tellStateChanged (kf::audio::Processor::Changed::parameterInfo);
        p.tellStateChanged (kf::audio::Processor::Changed::parameterNames);
    };
    act (d.get());
    mine.push_back ("latency " + std::to_string (d.getLatencySamples()));
   #if KALIBRE_TESTS_ASK_JUCE
    act (j.get());
    theirs.push_back ("latency " + std::to_string (j.getLatencySamples()));
    std::string a, b;
    for (auto& s : mine) a += s + "; ";
    for (auto& s : theirs) b += s + "; ";
    std::printf ("  Kalibre's: %s\n  JUCE's:    %s\n", a.c_str(), b.c_str());
    CHECK_EQ (a, b);
    refs::keepText ("device/listeners.txt", refs::joined (theirs));
    j.removeListener (&theirsHeard);
    j.get().getParameters()[1]->removeListener (&theirsFirst);
   #endif
    CHECK_EQ (refs::differingWords ("device/listeners.txt", mine), 0);
    d.removeListener (&mineHeard);
    d.getParameters()[1]->removeListener (&mineFirst);
}

TEST ("stage 6 (0199, layer 7): Kalibre's own device type plays as JUCE's processor does: bypassed, suspended, its description, programs and state")
{
    struct Doubler final : public kf::audio::Processor
    {
        kf::String getName() const override { return "Doubler"; }
        Layout layout() const override { Layout l; l.inputs = 1; l.outputs = 3; return l; }
        Description describe() const override { return { "Kalibre", "doubler", "Effect", false, "Doubles its input" }; }
        int getNumPrograms() const override { return 3; }
        int getCurrentProgram() const override { return program; }
        void setCurrentProgram (int i) override { program = i; }
        kf::String getProgramName (int i) const override { return "Program " + kf::String (i); }
        std::vector<std::uint8_t> getState() const override { return { (std::uint8_t) program, 7 }; }
        void setState (const std::uint8_t* data, std::size_t size) override { if (size > 0) program = data[0]; }
        void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer&) override
        {
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (ch, i, b.getSample (ch, i) * 2.0f);
        }
        int program = 0;
    };
    // What each side says, a line each: its sound played, bypassed and suspended, its
    // description, programs and state.
    auto fill = [] (auto& b) { for (int ch = 0; ch < b.getNumChannels(); ++ch) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (ch, i, 0.1f * (float) (ch + 1)); };
    auto heard = [] (const char* way, const auto& b, bool suspended)
    {
        std::string all;
        char n[32];
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i) { std::snprintf (n, sizeof n, "%.9g ", (double) b.getSample (ch, i)); all += n; }
        char first[96];
        std::snprintf (first, sizeof first, "%s: first samples %.2f %.2f %.2f, suspended %s, all ", way, b.getSample (0, 0), b.getSample (1, 0), b.getSample (2, 0),
                       suspended ? "yes" : "no");
        return std::string (first) + refs::fingerprint (all);
    };
    auto described = [] (const auto& d)
    {
        return std::vector<std::string> { "identifier " + d.createIdentifierString().toStdString(), "name " + d.name.toStdString(),
                                          "descriptive name " + d.descriptiveName.toStdString(), "format " + d.pluginFormatName.toStdString(),
                                          "category " + d.category.toStdString(), "maker " + d.manufacturerName.toStdString(),
                                          "version " + d.version.toStdString(), "file " + d.fileOrIdentifier.toStdString(),
                                          "ids " + std::to_string (d.deprecatedUid) + " " + std::to_string (d.uniqueId),
                                          std::string ("instrument ") + (d.isInstrument ? "yes" : "no"),
                                          "channels " + std::to_string (d.numInputChannels) + " " + std::to_string (d.numOutputChannels) };
    };
    auto hex = [] (const void* data, size_t size)
    {
        std::string s;
        char n[4];
        for (size_t i = 0; i < size; ++i) { std::snprintf (n, sizeof n, "%02x", ((const std::uint8_t*) data)[i]); s += n; }
        return s;
    };
    auto programs = [] (auto& p, std::vector<std::string>& lines, const std::string& state)
    {
        lines.push_back ("programs " + std::to_string (p.getNumPrograms()));
        p.setCurrentProgram (2);
        lines.push_back ("chosen " + std::to_string (p.getCurrentProgram()) + ", the second's name " + p.getProgramName (1).toStdString());
        lines.push_back ("state " + state);
        const std::uint8_t one[] = { 1, 0 };
        p.setStateInformation (one, 2);
        lines.push_back ("its state set, chosen " + std::to_string (p.getCurrentProgram()));
        lines.push_back ("name " + p.getName().toStdString());
        char tail[64];
        std::snprintf (tail, sizeof tail, "tail %.9g, takes MIDI %s", p.getTailLengthSeconds(), p.acceptsMidi() ? "yes" : "no");
        lines.push_back (tail);
    };

    std::vector<std::string> ours;
    {
        kal::DeviceInstance d (std::make_unique<Doubler>());
        d.prepareToPlay (48000.0, 64);
        for (int way = 0; way < 3; ++way)   // played, bypassed, suspended
        {
            kf::audio::Buffer<float> mine (3, 64);
            fill (mine);
            kf::midi::Buffer m;
            if (way == 2) d.suspendProcessing (true);
            if (way == 1) d.processBlockBypassed (mine, m); else d.processBlock (mine, m);
            ours.push_back (heard (way == 0 ? "played" : way == 1 ? "bypassed" : "suspended", mine, d.isSuspended()));
        }
        for (auto& l : described (d.getPluginDescription())) ours.push_back (l);
        d.setCurrentProgram (2);   // its state asked with the third program chosen
        const auto state = d.getStateInformation();
        programs (d, ours, hex (state.data(), state.size()));
    }
   #if KALIBRE_TESTS_ASK_JUCE
    std::vector<std::string> juces;
    {
        kal::OwnProcessor j (std::make_unique<Doubler>());
        j.setRateAndBufferSizeDetails (48000.0, 64);
        j.prepareToPlay (48000.0, 64);
        for (int way = 0; way < 3; ++way)
        {
            juce::AudioBuffer<float> theirs (3, 64);
            fill (theirs);
            juce::MidiBuffer jm;
            if (way == 2) j.suspendProcessing (true);
            if (way == 0) j.processBlock (theirs, jm);
            else if (way == 1) j.processBlockBypassed (theirs, jm);
            // JUCE's graph doesn't play a suspended processor: it clears its buffer, as Kalibre's device does itself.
            else if (j.isSuspended()) theirs.clear(); else j.processBlock (theirs, jm);
            juces.push_back (heard (way == 0 ? "played" : way == 1 ? "bypassed" : "suspended", theirs, j.isSuspended()));
        }
        juce::PluginDescription jd;
        j.fillInPluginDescription (jd);
        for (auto& l : described (jd)) juces.push_back (l);
        j.setCurrentProgram (2);
        juce::MemoryBlock state;
        j.getStateInformation (state);
        programs (j, juces, hex (state.getData(), state.getSize()));
    }
    for (size_t i = 0; i < std::max (ours.size(), juces.size()); ++i)
        CHECK_EQ ((i < ours.size() ? ours[i] : "(none)"), (i < juces.size() ? juces[i] : "(none)"));
    refs::keepText ("device/played.txt", refs::joined (juces));
   #endif
    for (auto& l : ours) std::printf ("  %s\n", l.c_str());
    CHECK_EQ (refs::differingWords ("device/played.txt", ours), 0);
}

TEST ("stage 6 (0199, layer 7, piece 5c): a device prepared to play is given no rate by it, as JUCE's processor: the rate is what was set (the graph sets it first), so a plug-in's window told the rate hears what JUCE's hosting tells it")
{
    struct Quiet final : public kf::audio::Processor
    {
        kf::String getName() const override { return "Quiet"; }
        void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
    };
    // The same steps on either side, what it says it was given after each.
    auto given = [] (auto& p)
    {
        std::vector<std::string> said;
        auto note = [&] (const char* what) { said.push_back (std::string (what) + ": " + std::to_string (p.getSampleRate()) + " " + std::to_string (p.getBlockSize())); };
        note ("made");
        p.prepareToPlay (48000.0, 256);
        note ("prepared");
        p.setRateAndBufferSizeDetails (44100.0, 128);
        note ("set");
        p.prepareToPlay (96000.0, 64);
        note ("prepared at another");
        p.setPlayConfigDetails (2, 2, 88200.0, 32);
        note ("its play set");
        return said;
    };
    kal::DeviceInstance d (std::make_unique<Quiet>());
    const auto mine = given (d);
   #if KALIBRE_TESTS_ASK_JUCE
    kal::OwnProcessor j (std::make_unique<Quiet>());
    const auto theirs = given (j);
    CHECK_EQ (mine.size(), theirs.size());
    for (size_t i = 0; i < mine.size(); ++i)
        if (mine[i] != theirs[i]) { std::printf ("  Kalibre's \"%s\", JUCE's \"%s\"\n", mine[i].c_str(), theirs[i].c_str()); CHECK (mine[i] == theirs[i]); }
    refs::keepText ("device/rates.txt", refs::joined (theirs));
   #endif
    CHECK_EQ (refs::differingWords ("device/rates.txt", mine), 0);
}
