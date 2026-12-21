// kf::audio parameters (0199, layer 3). Their match with JUCE's, value for value and
// word for word, is in the app tests (Tests/App/TestJuceGone.cpp).

#include "Check.h"
#include "Parameter.h"

using namespace kf::audio;

namespace
{
struct Heard : Parameter::Listener
{
    std::vector<std::string> said;
    void parameterValueChanged (int i, float v) override { said.push_back ("value " + std::to_string (i) + " " + std::to_string (v)); }
    void parameterGestureChanged (int i, bool on) override { said.push_back ("gesture " + std::to_string (i) + (on ? " on" : " off")); }
};
} // namespace

TEST ("parameter (0199, layer 3): a knob's range, snapped to its interval, skewed; its words to the interval's places; set by its 0..1 or its value, its listeners and owner told")
{
    ParameterFloat gain ("gain", 1, "Volume", Range<float> (-60.0f, 12.0f, 0.1f, 2.5f), 0.0f, { "dB" });
    CHECK_EQ (gain.get(), 0.0f);
    CHECK_EQ (gain.getLabel(), kf::String ("dB"));
    CHECK_EQ (gain.getName (3), kf::String ("Vol"));
    CHECK (gain.getValue() > 0.0f && gain.getValue() < 1.0f);
    CHECK_EQ (gain.getNumSteps(), Parameter::defaultNumSteps());   // continuous, as JUCE's says
    gain.setValue (1.0f);
    CHECK_EQ (gain.get(), 12.0f);
    gain.setValue (0.0f);
    CHECK_EQ (gain.get(), -60.0f);
    CHECK_EQ (gain.getText (1.0f, 0), kf::String ("12.0"));          // one place, as 0.1 shows
    CHECK_EQ (gain.getText (1.0f, 2), kf::String ("12"));
    CHECK_EQ (gain.getValueForText ("12"), 1.0f);

    Heard heard, owner;
    gain.setParameterIndex (4);
    gain.addListener (&heard);
    gain.addListener (&heard);   // once only
    gain.setOwner (&owner);
    gain.beginChangeGesture();
    gain = 12.0f;
    gain = 12.0f;                // the same: nothing told
    gain.endChangeGesture();
    CHECK ((heard.said == std::vector<std::string> { "gesture 4 on", "value 4 1.000000", "gesture 4 off" }));
    CHECK (owner.said == heard.said);
    gain.removeListener (&heard);
    gain = 0.0f;
    CHECK_EQ (heard.said.size(), (size_t) 3);

    ParameterFloat plain ("x", 1, "X", 0.0f, 10.0f, 5.0f);   // steps of 0.01: two places
    CHECK_EQ (plain.getText (0.5f, 0), kf::String ("5.00"));
    Range<float> centred (20.0f, 20000.0f);
    centred.setSkewForCentre (1000.0f);
    CHECK (std::abs (centred.convertFrom0to1 (0.5f) - 1000.0f) < 0.01f);
}

TEST ("parameter (0199, layer 3): a switch, a choice and a whole number: their steps, words and values; a choice outside its list has no words")
{
    ParameterBool on ("on", 1, "On", true);
    CHECK (on.get());
    CHECK (on.isBoolean() && on.isDiscrete());
    CHECK_EQ (on.getNumSteps(), 2);
    CHECK_EQ (on.getText (0.2f, 0), kf::String ("Off"));
    CHECK_EQ (on.getValueForText ("Yes"), 1.0f);
    CHECK_EQ (on.getValueForText ("false"), 0.0f);
    CHECK_EQ (on.getValueForText ("7"), 1.0f);
    CHECK ((on.getAllValueStrings() == std::vector<kf::String> { "Off", "On" }));

    ParameterChoice bands ("bands", 1, "Bands", { "2", "3", "4" }, 1);
    CHECK_EQ (bands.getIndex(), 1);
    CHECK_EQ (bands.getDefaultValue(), 0.5f);
    CHECK_EQ (bands.getNumSteps(), 3);
    bands.setValue (1.0f);
    CHECK_EQ (bands.getCurrentChoiceName(), kf::String ("4"));
    CHECK_EQ (bands.getValueForText ("3"), 0.5f);
    CHECK_EQ (bands.getValueForText ("9"), 0.0f);
    CHECK_EQ (bands.choiceAt (7), kf::String());

    ParameterInt steps ("steps", 1, "Steps", 1, 16, 4);
    CHECK_EQ (steps.get(), 4);
    CHECK_EQ (steps.getNumSteps(), 16);
    steps.setValue (0.5f);
    CHECK_EQ (steps.get(), 8);   // 8.5, halves to even
    CHECK_EQ (steps.getText (1.0f, 0), kf::String ("16"));
}
