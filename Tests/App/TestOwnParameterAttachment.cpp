// kf::audio::ParameterAttachment, a control on screen tied to a device's own parameter
// (0199 layer 7, piece 5c, step 4, part 3), against JUCE's ParameterAttachment on a JUCE
// parameter of the same range: the control hears the same values at the same moments, and
// what it sets reaches the parameter as the same values and gestures.

#include "Check.h"
#include "Parameter.h"
#include "ParameterAttachment.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace
{
std::string num (float v) { char b[32]; std::snprintf (b, sizeof b, "%.6g", (double) v); return b; }

// What the parameter's own listeners hear: the values set and the gestures.
struct Heard final : public kf::audio::Parameter::Listener, public juce::AudioProcessorParameter::Listener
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
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    log.push_back ("pending, then gone");
    std::thread ([&p] { p.setValueNotifyingHost (0.125f); }).join();
    a.reset();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    p.removeListener (&heard);
    return log;
}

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

void same (const std::vector<std::string>& own, const std::vector<std::string>& juce)
{
    CHECK_EQ (own.size(), juce.size());
    for (size_t i = 0; i < own.size() && i < juce.size(); ++i)
        if (own[i] != juce[i]) { std::printf ("  step %d: Kalibre's \"%s\", JUCE's \"%s\"\n", (int) i, own[i].c_str(), juce[i].c_str()); CHECK (own[i] == juce[i]); }
}
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own parameter attachment tells a control and sets its parameter as JUCE's does: at once, later from another thread, in gestures, never the same value twice")
{
    // A skewed knob, a stepped one and one with a symmetric skew.
    struct Shape { float start, end, interval, skew; bool symmetric; float def; };
    const std::vector<Shape> shapes {
        { 20.0f, 20000.0f, 0.0f, 0.3f, false, 1000.0f },
        { -24.0f, 24.0f, 0.5f, 1.0f, false, 0.0f },
        { -1.0f, 1.0f, 0.0f, 0.5f, true, 0.0f },
    };
    for (const auto& s : shapes)
    {
        const std::vector<float> settings { s.def, s.start, s.end, (s.start + s.end) / 2.0f, s.start + (s.end - s.start) * 0.1f,
                                            s.start + (s.end - s.start) * 0.1f, s.end + 100.0f, s.start - 100.0f };
        kf::audio::ParameterFloat own ("k", 1, "Knob", kf::audio::Range<float> (s.start, s.end, s.interval, s.skew, s.symmetric), s.def);
        Holder holder;
        auto* juce = new juce::AudioParameterFloat (juce::ParameterID { "k", 1 }, "Knob",
                                                    juce::NormalisableRange<float> (s.start, s.end, s.interval, s.skew, s.symmetric), s.def);
        holder.addParameter (juce);
        same (steps<kf::audio::ParameterAttachment> (own, settings), steps<juce::ParameterAttachment> (*juce, settings));
    }
}
