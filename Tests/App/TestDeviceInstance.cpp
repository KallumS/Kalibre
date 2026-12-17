// kal::DeviceInstance, Kalibre's own device type (0199 layer 7, piece 5c, step 4), against
// JUCE's processor (a kf processor held for JUCE, OwnProcessor, which uses JUCE's own
// rules for its buses and listeners): every answer the same.

#include "Check.h"
#include "DeviceInstance.h"
#include "OwnProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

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

juce::AudioChannelSet setOf (int n)
{
    return n == 0 ? juce::AudioChannelSet::disabled()
         : n == 1 ? juce::AudioChannelSet::mono() : n == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (n);
}

std::string said (const kal::DeviceInstance::Layout& l)
{
    std::string s = "in";
    for (int c : l.inputs) s += " " + std::to_string (c);
    s += " / out";
    for (int c : l.outputs) s += " " + std::to_string (c);
    return s;
}

kal::DeviceInstance::Layout layoutOf (const juce::AudioProcessor& p)
{
    kal::DeviceInstance::Layout l;
    for (int i = 0; i < p.getBusCount (true); ++i) l.inputs.push_back (p.getChannelCountOfBus (true, i));
    for (int i = 0; i < p.getBusCount (false); ++i) l.outputs.push_back (p.getChannelCountOfBus (false, i));
    return l;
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
    int ops = 0, differ = 0;
    for (const auto& kind : kinds)
    {
        kal::DeviceInstance d (std::make_unique<Ruled> (kind.rule, kind.layout));
        kal::OwnProcessor j (std::make_unique<Ruled> (kind.rule, kind.layout));
        auto& dr = static_cast<Ruled&> (d.get());
        auto& jr = static_cast<Ruled&> (j.get());
        auto compare = [&] (const std::string& what, bool mine, bool theirs)
        {
            ++ops;
            const auto a = everything (d), b = everything (j);
            if (a != b || mine != theirs)
            {
                if (++differ <= 12)
                    std::printf ("    %s, %s: Kalibre's %s (%s); JUCE's %s (%s)\n", kind.name, what.c_str(), mine ? "yes" : "no", a.c_str(),
                                 theirs ? "yes" : "no", b.c_str());
            }
            CHECK_EQ (a, b);
            CHECK_EQ (mine, theirs);
        };
        compare ("as made", true, true);
        std::mt19937 random (1234);
        auto pick = [&] (int n) { return (int) (random() % (unsigned) n); };
        for (int step = 0; step < 300; ++step)
        {
            const int what = pick (6);
            if (step % 50 == 25) { dr.locked = jr.locked = ! dr.locked; }
            if (what <= 1)   // a set turned on or off
            {
                const bool in = pick (2) == 0;
                if (d.getBusCount (in) == 0) continue;
                const int i = pick (d.getBusCount (in));
                const bool on = pick (3) != 0;
                compare ("set " + std::to_string (i) + (in ? " in " : " out ") + (on ? "on" : "off"),
                         d.getBus (in, i)->enable (on), j.getBus (in, i)->enable (on));
            }
            else if (what == 2 || what == 3)   // a whole layout set, or asked about
            {
                kal::DeviceInstance::Layout l = d.getBusesLayout();
                for (auto* v : { &l.inputs, &l.outputs }) for (auto& c : *v) c = pick (4) == 0 ? 0 : 1 + pick (3);
                if (what == 2) compare ("layout " + said (l) + " set", d.setBusesLayout (l), j.setBusesLayout (juceLayout (l)));
                else compare ("layout " + said (l) + " asked", d.checkBusesLayoutSupported (l), j.checkBusesLayoutSupported (juceLayout (l)));
            }
            else if (what == 4)   // a layout with the wrong number of sets, asked about
            {
                kal::DeviceInstance::Layout l = d.getBusesLayout();
                l.outputs.push_back (2);
                compare ("too many sets asked", d.checkBusesLayoutSupported (l), j.checkBusesLayoutSupported (juceLayout (l)));
            }
            else   // its main sets from inside it, the others off
            {
                const int ins = pick (3), outs = 1 + pick (2);
                d.setPlayConfigDetails (ins, outs, 48000.0, 512);
                j.setPlayConfigDetails (ins, outs, 48000.0, 512);
                compare ("main sets " + std::to_string (ins) + " " + std::to_string (outs), d.getSampleRate() == 48000.0, j.getSampleRate() == 48000.0);
            }
        }
    }
    std::printf ("  %d answers compared, %d differ\n", ops, differ);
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
    // Each parameter's own listener, to see it's told first on both sides.
    struct First final : kf::audio::Parameter::Listener
    {
        std::vector<std::string>& log;
        explicit First (std::vector<std::string>& l) : log (l) {}
        void parameterValueChanged (int i, float) override { log.push_back ("its own " + std::to_string (i)); }
        void parameterGestureChanged (int, bool) override {}
    } mineFirst (mine), theirsFirst (theirs);

    kal::DeviceInstance d (std::make_unique<WithParams>());
    kal::OwnProcessor j (std::make_unique<WithParams>());
    d.addListener (&mineHeard);
    j.addListener (&theirsHeard);
    d.getParameters()[1]->addListener (&mineFirst);
    j.get().getParameters()[1]->addListener (&theirsFirst);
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
    act (j.get());
    std::string a, b;
    for (auto& s : mine) a += s + "; ";
    for (auto& s : theirs) b += s + "; ";
    std::printf ("  Kalibre's: %s\n  JUCE's:    %s\n", a.c_str(), b.c_str());
    CHECK_EQ (a, b);
    CHECK_EQ (d.getLatencySamples(), j.getLatencySamples());
    d.removeListener (&mineHeard);
    j.removeListener (&theirsHeard);
    d.getParameters()[1]->removeListener (&mineFirst);
    j.get().getParameters()[1]->removeListener (&theirsFirst);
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
    kal::DeviceInstance d (std::make_unique<Doubler>());
    kal::OwnProcessor j (std::make_unique<Doubler>());
    d.prepareToPlay (48000.0, 64);
    j.setRateAndBufferSizeDetails (48000.0, 64);
    j.prepareToPlay (48000.0, 64);
    auto fill = [] (kf::audio::Buffer<float>& b) { for (int ch = 0; ch < b.getNumChannels(); ++ch) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (ch, i, 0.1f * (float) (ch + 1)); };
    auto same = [] (const kf::audio::Buffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < a.getNumChannels(); ++ch)
            for (int i = 0; i < a.getNumSamples(); ++i) if (a.getSample (ch, i) != b.getSample (ch, i)) return false;
        return true;
    };
    for (int way = 0; way < 3; ++way)   // played, bypassed, suspended
    {
        kf::audio::Buffer<float> mine (3, 64);
        juce::AudioBuffer<float> theirs (3, 64);
        fill (mine);
        for (int ch = 0; ch < 3; ++ch) for (int i = 0; i < 64; ++i) theirs.setSample (ch, i, mine.getSample (ch, i));
        kf::midi::Buffer m;
        juce::MidiBuffer jm;
        if (way == 2) { d.suspendProcessing (true); j.suspendProcessing (true); }
        if (way == 0) { d.processBlock (mine, m); j.processBlock (theirs, jm); }
        else if (way == 1) { d.processBlockBypassed (mine, m); j.processBlockBypassed (theirs, jm); }
        else
        {
            // JUCE's graph doesn't play a suspended processor: it clears its buffer, as Kalibre's device does itself.
            d.processBlock (mine, m);
            if (j.isSuspended()) theirs.clear(); else j.processBlock (theirs, jm);
        }
        std::printf ("  %s: the same? %s; first samples %.2f %.2f %.2f\n", way == 0 ? "played" : way == 1 ? "bypassed" : "suspended",
                     same (mine, theirs) ? "yes" : "no", mine.getSample (0, 0), mine.getSample (1, 0), mine.getSample (2, 0));
        CHECK (same (mine, theirs));
        CHECK_EQ (d.isSuspended(), j.isSuspended());
    }
    juce::PluginDescription jd;
    j.fillInPluginDescription (jd);
    CHECK (kal::toJuce (d.getPluginDescription()).isDuplicateOf (jd));
    CHECK_EQ (d.getPluginDescription().createIdentifierString().toStdString(), jd.createIdentifierString().toStdString());
    CHECK_EQ (d.getPluginDescription().descriptiveName.toStdString(), jd.descriptiveName.toStdString());
    CHECK_EQ (d.getNumPrograms(), j.getNumPrograms());
    d.setCurrentProgram (2);
    j.setCurrentProgram (2);
    CHECK_EQ (d.getCurrentProgram(), j.getCurrentProgram());
    CHECK_EQ (d.getProgramName (1).toStdString(), j.getProgramName (1).toStdString());
    juce::MemoryBlock theirs;
    j.getStateInformation (theirs);
    const auto mine = d.getStateInformation();
    CHECK (mine.size() == theirs.getSize() && std::memcmp (mine.data(), theirs.getData(), mine.size()) == 0);
    const std::uint8_t one[] = { 1, 0 };
    d.setStateInformation (one, 2);
    j.setStateInformation (one, 2);
    CHECK_EQ (d.getCurrentProgram(), j.getCurrentProgram());
    CHECK_EQ (d.getName().toStdString(), j.getName().toStdString());
    CHECK_EQ (d.getTailLengthSeconds(), j.getTailLengthSeconds());
    CHECK_EQ (d.acceptsMidi(), j.acceptsMidi());
}

TEST ("stage 6 (0199, layer 7, piece 5c): a device prepared to play is given no rate by it, as JUCE's processor: the rate is what was set (the graph sets it first), so a plug-in's window told the rate hears what JUCE's hosting tells it")
{
    struct Quiet final : public kf::audio::Processor
    {
        kf::String getName() const override { return "Quiet"; }
        void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
    };
    kal::DeviceInstance d (std::make_unique<Quiet>());
    kal::OwnProcessor j (std::make_unique<Quiet>());
    std::vector<std::string> mine, theirs;
    auto note = [&] (const char* what)
    {
        mine.push_back (std::string (what) + ": " + std::to_string (d.getSampleRate()) + " " + std::to_string (d.getBlockSize()));
        theirs.push_back (std::string (what) + ": " + std::to_string (j.getSampleRate()) + " " + std::to_string (j.getBlockSize()));
    };
    note ("made");
    d.prepareToPlay (48000.0, 256);
    j.prepareToPlay (48000.0, 256);
    note ("prepared");
    d.setRateAndBufferSizeDetails (44100.0, 128);
    j.setRateAndBufferSizeDetails (44100.0, 128);
    note ("set");
    d.prepareToPlay (96000.0, 64);
    j.prepareToPlay (96000.0, 64);
    note ("prepared at another");
    d.setPlayConfigDetails (2, 2, 88200.0, 32);
    j.setPlayConfigDetails (2, 2, 88200.0, 32);
    note ("its play set");
    CHECK_EQ (mine.size(), theirs.size());
    for (size_t i = 0; i < mine.size(); ++i)
        if (mine[i] != theirs[i]) { std::printf ("  Kalibre's \"%s\", JUCE's \"%s\"\n", mine[i].c_str(), theirs[i].c_str()); CHECK (mine[i] == theirs[i]); }
}
