// kf::audio parameters (0199, layer 3): JUCE's rules, sums and words. See Parameter.h.

#include "Parameter.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace kf::audio
{
namespace
{
// JUCE's approximatelyEqual for floats.
bool nearlyEqual (float a, float b)
{
    if (! (std::isfinite (a) && std::isfinite (b))) return a == b;
    const float diff = std::abs (a - b);
    return diff <= std::numeric_limits<float>::min()
        || diff <= std::numeric_limits<float>::epsilon() * std::max (std::abs (a), std::abs (b));
}
} // namespace

//==============================================================================
std::vector<String> Parameter::getAllValueStrings() const
{
    std::vector<String> all;
    if (! isDiscrete()) return all;
    const int maxIndex = getNumSteps() - 1;
    for (int i = 0; i < getNumSteps(); ++i) all.push_back (getText ((float) i / (float) maxIndex, 1024));
    return all;
}

void Parameter::setValueNotifyingHost (float newValue)
{
    setValue (newValue);
    sendValueChangedMessageToListeners (newValue);
}

void Parameter::beginChangeGesture()
{
    std::lock_guard<std::recursive_mutex> l (lock);
    for (int i = (int) listeners.size(); --i >= 0;)
        if (i < (int) listeners.size()) listeners[(size_t) i]->parameterGestureChanged (index, true);
    if (owner != nullptr) owner->parameterGestureChanged (index, true);
}

void Parameter::endChangeGesture()
{
    std::lock_guard<std::recursive_mutex> l (lock);
    for (int i = (int) listeners.size(); --i >= 0;)
        if (i < (int) listeners.size()) listeners[(size_t) i]->parameterGestureChanged (index, false);
    if (owner != nullptr) owner->parameterGestureChanged (index, false);
}

void Parameter::sendValueChangedMessageToListeners (float newValue)
{
    std::lock_guard<std::recursive_mutex> l (lock);
    for (int i = (int) listeners.size(); --i >= 0;)
        if (i < (int) listeners.size()) listeners[(size_t) i]->parameterValueChanged (index, newValue);
    if (owner != nullptr) owner->parameterValueChanged (index, newValue);
}

void Parameter::addListener (Listener* l)
{
    std::lock_guard<std::recursive_mutex> g (lock);
    if (std::find (listeners.begin(), listeners.end(), l) == listeners.end()) listeners.push_back (l);
}

void Parameter::removeListener (Listener* l)
{
    std::lock_guard<std::recursive_mutex> g (lock);
    if (auto it = std::find (listeners.begin(), listeners.end(), l); it != listeners.end()) listeners.erase (it);
}

//==============================================================================
int RangedParameter::getNumSteps() const
{
    const auto& r = getNormalisableRange();
    if (r.interval > 0) return (int) ((r.end - r.start) / r.interval) + 1;
    return defaultNumSteps();
}

//==============================================================================
ParameterFloat::ParameterFloat (String id, int versionHint, String nm, Range<float> r, float def,
                                Attributes a, ToText to, FromText from)
    : RangedParameter (std::move (id), versionHint, std::move (nm), std::move (a)),
      range (std::move (r)), value (def), valueDefault (def), toText (std::move (to)), fromText (std::move (from))
{
    if (! toText)
    {
        // As many places as the interval shows (JUCE's: 7 for none).
        int places = 7;
        if (! nearlyEqual (range.interval, 0.0f))
        {
            if (nearlyEqual (std::abs (range.interval - std::floor (range.interval)), 0.0f)) places = 0;
            else
            {
                auto v = std::abs (roundToInt (range.interval * std::pow (10, places)));
                while ((v % 10) == 0 && places > 0) { --places; v /= 10; }
            }
        }
        toText = [places] (float v, int length)
        {
            String asText (v, places);
            return length > 0 ? asText.substring (0, length) : asText;
        };
    }
    if (! fromText) fromText = [] (const String& text) { return text.getFloatValue(); };
}

ParameterFloat::ParameterFloat (String id, int versionHint, String nm, float minValue, float maxValue, float def)
    : ParameterFloat (std::move (id), versionHint, std::move (nm), Range<float> (minValue, maxValue, 0.01f), def)
{
}

ParameterFloat& ParameterFloat::operator= (float newValue)
{
    if (! nearlyEqual (value.load(), newValue)) setValueNotifyingHost (convertTo0to1 (newValue));
    return *this;
}

//==============================================================================
ParameterBool::ParameterBool (String id, int versionHint, String nm, bool def, Attributes a, ToText to, FromText from)
    : RangedParameter (std::move (id), versionHint, std::move (nm), std::move (a)),
      value (def ? 1.0f : 0.0f), valueDefault (def), toText (std::move (to)), fromText (std::move (from))
{
    if (! toText) toText = [] (bool v, int) { return v ? String ("On") : String ("Off"); };
    if (! fromText)
        fromText = [] (const String& text)
        {
            const auto lower = text.toLowerCase();
            for (auto* on : { "on", "yes", "true" }) if (lower == String (on)) return true;
            for (auto* off : { "off", "no", "false" }) if (lower == String (off)) return false;
            return text.getIntValue() != 0;
        };
}

ParameterBool& ParameterBool::operator= (bool newValue)
{
    if (get() != newValue) setValueNotifyingHost (newValue ? 1.0f : 0.0f);
    return *this;
}

//==============================================================================
namespace
{
Range<float> choiceRange (std::size_t count)
{
    Range<float> r (0.0f, (float) count - 1.0f,
                    [] (float, float end, float v) { return std::clamp (v * end, 0.0f, end); },
                    [] (float, float end, float v) { return std::clamp (v / end, 0.0f, 1.0f); },
                    [] (float start, float end, float v) { return (float) roundToInt (std::clamp (v, start, end)); });
    r.interval = 1.0f;
    return r;
}

Range<float> intRange (int minValue, int maxValue)
{
    Range<float> r ((float) minValue, (float) maxValue,
                    [] (float start, float end, float v) { return std::clamp (v * (end - start) + start, start, end); },
                    [] (float start, float end, float v) { return std::clamp ((v - start) / (end - start), 0.0f, 1.0f); },
                    [] (float start, float end, float v) { return (float) roundToInt (std::clamp (v, start, end)); });
    r.interval = 1.0f;
    return r;
}
} // namespace

ParameterChoice::ParameterChoice (String id, int versionHint, String nm, std::vector<String> c, int def,
                                  Attributes a, ToText to, FromText from)
    : RangedParameter (std::move (id), versionHint, std::move (nm), std::move (a)),
      choices (std::move (c)), range (choiceRange (choices.size())), value ((float) def),
      defaultValue (convertTo0to1 ((float) def)), toText (std::move (to)), fromText (std::move (from))
{
    if (! toText) toText = [this] (int i, int) { return choiceAt (i); };
    if (! fromText)
        fromText = [this] (const String& text)
        {
            for (std::size_t i = 0; i < choices.size(); ++i) if (choices[i] == text) return (int) i;
            return -1;
        };
}

ParameterChoice& ParameterChoice::operator= (int newValue)
{
    if (getIndex() != newValue) setValueNotifyingHost (convertTo0to1 ((float) newValue));
    return *this;
}

//==============================================================================
ParameterInt::ParameterInt (String id, int versionHint, String nm, int minValue, int maxValue, int def,
                            Attributes a, ToText to, FromText from)
    : RangedParameter (std::move (id), versionHint, std::move (nm), std::move (a)),
      range (intRange (minValue, maxValue)), value ((float) def), defaultValue (convertTo0to1 ((float) def)),
      toText (std::move (to)), fromText (std::move (from))
{
    if (! toText) toText = [] (int v, int) { return String (v); };
    if (! fromText) fromText = [] (const String& text) { return text.getIntValue(); };
}

ParameterInt& ParameterInt::operator= (int newValue)
{
    if (get() != newValue) setValueNotifyingHost (convertTo0to1 ((float) newValue));
    return *this;
}

} // namespace kf::audio
