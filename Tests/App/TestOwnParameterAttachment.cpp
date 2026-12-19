// kf::audio::ParameterAttachment, a control on screen tied to a device's own parameter
// (0199 layer 7, piece 5c, step 4, part 3), against JUCE's ParameterAttachment on a JUCE
// parameter of the same range: the control hears the same values at the same moments, and
// what it sets reaches the parameter as the same values and gestures. Since piece 8 JUCE's
// log is kept (Tests/App/References/parameters/), asked live only while JUCE is here.

#include "Check.h"
#include "Messages.h"
#include "Parameter.h"
#include "ParameterAttachment.h"
#include "References.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_audio_processors/juce_audio_processors.h>
#endif

#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace
{
std::string num (float v) { char b[32]; std::snprintf (b, sizeof b, "%.6g", (double) v); return b; }

// What the parameter's own listeners hear: the values set and the gestures.
struct Heard final : public kf::audio::Parameter::Listener
                  #if KALIBRE_TESTS_ASK_JUCE
                   , public juce::AudioProcessorParameter::Listener
                  #endif
{
    std::vector<std::string>& log;
    explicit Heard (std::vector<std::string>& l) : log (l) {}
    void parameterValueChanged (int, float v) override { log.push_back ("set " + num (v)); }
    void parameterGestureChanged (int, bool starting) override { log.push_back (starting ? "begin" : "end"); }
};

// The same steps on either kind: Attachment is JUCE's or Kalibre's, Param its parameter.
template <typename Attachment, typename Param>
std::vector<std::string> steps (Param& p, std::vector<float> settings)
{
    std::vector<std::string> log;
    Heard heard (log);
    p.addListener (&heard);
    auto a = std::make_unique<Attachment> (p, [&log] (float v) { log.push_back ("told " + num (v)); });
    log.push_back ("made");
    a->sendInitialUpdate();
    for (float v : settings) a->setValueAsCompleteGesture (v);   // clicks, one the value it has
    a->beginGesture();
    for (float v : settings) a->setValueAsPartOfGesture (v);     // a drag
    a->endGesture();
    p.setValueNotifyingHost (0.25f);                              // the device, on the message thread
    log.push_back ("from another thread");
    std::thread ([&p] { p.setValueNotifyingHost (0.5f); p.setValueNotifyingHost (0.75f); }).join();
    log.push_back ("not yet: " + std::to_string (log.size()));
    kf::messages::runDispatchLoopUntil (50);
    log.push_back ("pending, then gone");
    std::thread ([&p] { p.setValueNotifyingHost (0.125f); }).join();
    a.reset();
    kf::messages::runDispatchLoopUntil (50);
    p.removeListener (&heard);
    return log;
}

// A skewed knob, a stepped one and one with a symmetric skew.
struct Knob { float start, end, interval, skew; bool symmetric; float def; };
const std::vector<Knob> knobs {
    { 20.0f, 20000.0f, 0.0f, 0.3f, false, 1000.0f },
    { -24.0f, 24.0f, 0.5f, 1.0f, false, 0.0f },
    { -1.0f, 1.0f, 0.0f, 0.5f, true, 0.0f },
};
std::vector<float> settingsFor (const Knob& s)
{
    return { s.def, s.start, s.end, (s.start + s.end) / 2.0f, s.start + (s.end - s.start) * 0.1f,
             s.start + (s.end - s.start) * 0.1f, s.end + 100.0f, s.start - 100.0f };
}

#if KALIBRE_TESTS_ASK_JUCE
// JUCE's parameters want a processor around them for gestures.
struct Holder final : public juce::AudioProcessor
{
    const juce::String getName() const override { return "Holder"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

std::vector<std::string> juces()
{
    std::vector<std::string> all;
    for (const auto& s : knobs)
    {
        Holder holder;
        auto* juce = new juce::AudioParameterFloat (juce::ParameterID { "k", 1 }, "Knob",
                                                    juce::NormalisableRange<float> (s.start, s.end, s.interval, s.skew, s.symmetric), s.def);
        holder.addParameter (juce);
        for (auto& l : steps<juce::ParameterAttachment> (*juce, settingsFor (s))) all.push_back (l);
    }
    return all;
}
#endif
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own parameter attachment tells a control and sets its parameter as JUCE's does: at once, later from another thread, in gestures, never the same value twice")
{
    namespace refs = kal::testing::references;
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepText ("parameters/attachment.txt", refs::joined (juces()));
   #endif
    std::vector<std::string> ours;
    for (const auto& s : knobs)
    {
        kf::audio::ParameterFloat own ("k", 1, "Knob", kf::audio::Range<float> (s.start, s.end, s.interval, s.skew, s.symmetric), s.def);
        for (auto& l : steps<kf::audio::ParameterAttachment> (own, settingsFor (s))) ours.push_back (l);
    }
    const int apart = refs::differingWords ("parameters/attachment.txt", ours);
    std::printf ("  %d steps, %d apart\n", (int) ours.size(), apart);
    CHECK_EQ (apart, 0);
}
