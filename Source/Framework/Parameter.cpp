// kf::audio parameters (0199, layer 3; written again for Kalibre, 0201). See Parameter.h.

#include "Parameter.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace kf::audio
{
namespace
{
// Equal but for rounding: within a float's smallest normal number, or within its epsilon
// of the larger. Infinities and NaNs only equal to themselves.
bool sameFloat (float a, float b)
{
    if (! std::isfinite (a) || ! std::isfinite (b)) return a == b;
    const float apart = std::abs (a - b);
    return apart <= std::numeric_limits<float>::min()
        || apart <= std::numeric_limits<float>::epsilon() * std::max (std::abs (a), std::abs (b));
}
} // namespace

//==============================================================================
// Every step's words, from the first (0) to the last (1).
std::vector<String> Parameter::getAllValueStrings() const
{
    std::vector<String> words;
    if (! isDiscrete()) return words;
    const int steps = getNumSteps(), last = steps - 1;
    for (int i = 0; i < steps; ++i) words.push_back (getText ((float) i / (float) last, 1024));
    return words;
}

void Parameter::setValueNotifyingHost (float newValue)
{
    setValue (newValue);
    sendValueChangedMessageToListeners (newValue);
}

// The listeners, the latest added first (one may take itself off while it's told), then
// the owner.
template <typename Tell>
void Parameter::tellEveryone (Tell tell)
{
    const std::lock_guard<std::recursive_mutex> held (lock);
    for (size_t i = listeners.size(); i > 0; --i)
        if (i <= listeners.size()) tell (*listeners[i - 1]);
    if (owner != nullptr) tell (*owner);
}

void Parameter::beginChangeGesture()
{
    tellEveryone ([this] (Listener& l) { l.parameterGestureChanged (index, true); });
}

void Parameter::endChangeGesture()
{
    tellEveryone ([this] (Listener& l) { l.parameterGestureChanged (index, false); });
}

void Parameter::sendValueChangedMessageToListeners (float newValue)
{
    tellEveryone ([this, newValue] (Listener& l) { l.parameterValueChanged (index, newValue); });
}

void Parameter::addListener (Listener* l)
{
    const std::lock_guard<std::recursive_mutex> held (lock);
    if (std::find (listeners.begin(), listeners.end(), l) == listeners.end()) listeners.push_back (l);
}

void Parameter::removeListener (Listener* l)
{
    const std::lock_guard<std::recursive_mutex> held (lock);
    listeners.erase (std::remove (listeners.begin(), listeners.end(), l), listeners.end());
}

//==============================================================================
// As many steps as the interval fits, and the start; "continuous" without one.
int RangedParameter::getNumSteps() const
{
    const auto& r = getNormalisableRange();
    return r.interval > 0 ? (int) ((r.end - r.start) / r.interval) + 1 : defaultNumSteps();
}

//==============================================================================
namespace
{
// The decimal places a knob's value is said with: as many as its interval shows (none for
// a whole number's), 7 without one.
int placesFor (float interval)
{
    constexpr int most = 7;
    if (sameFloat (interval, 0.0f)) return most;
    if (sameFloat (std::abs (interval - std::floor (interval)), 0.0f)) return 0;
    int places = most;
    for (int digits = std::abs (roundToInt (interval * std::pow (10.0, most))); places > 0 && digits % 10 == 0; digits /= 10) --places;
    return places;
}
} // namespace

ParameterFloat::ParameterFloat (String id, int versionHint, String nm, Range<float> r, float def,
                                Attributes a, ToText to, FromText from)
    : RangedParameter (std::move (id), versionHint, std::move (nm), std::move (a)),
      range (std::move (r)), value (def), valueDefault (def), toText (std::move (to)), fromText (std::move (from))
{
    if (! toText)
        toText = [places = placesFor (range.interval)] (float v, int length)
        {
            String said (v, places);
            // Never minus nothing: a hair below 0 reads "0.00" (UAT 23 December).
            if (said.startsWithChar ('-') && said.containsOnly ("-0.")) said = said.substring (1);
            return length > 0 ? said.substring (0, length) : said;
        };
    if (! fromText) fromText = [] (const String& text) { return text.getFloatValue(); };
}

ParameterFloat::ParameterFloat (String id, int versionHint, String nm, float minValue, float maxValue, float def)
    : ParameterFloat (std::move (id), versionHint, std::move (nm), Range<float> (minValue, maxValue, 0.01f), def)
{
}

ParameterFloat& ParameterFloat::operator= (float newValue)
{
    if (! sameFloat (value.load(), newValue)) setValueNotifyingHost (convertTo0to1 (newValue));
    return *this;
}

//==============================================================================
namespace
{
// On or off in words: on, yes, true; off, no, false (any case); else a number, not 0 for on.
bool switchFromWords (const String& text)
{
    const auto lower = text.toLowerCase();
    if (lower == String ("on") || lower == String ("yes") || lower == String ("true")) return true;
    if (lower == String ("off") || lower == String ("no") || lower == String ("false")) return false;
    return text.getIntValue() != 0;
}
} // namespace

ParameterBool::ParameterBool (String id, int versionHint, String nm, bool def, Attributes a, ToText to, FromText from)
    : RangedParameter (std::move (id), versionHint, std::move (nm), std::move (a)),
      value (def ? 1.0f : 0.0f), valueDefault (def), toText (std::move (to)), fromText (std::move (from))
{
    if (! toText) toText = [] (bool on, int) { return String (on ? "On" : "Off"); };
    if (! fromText) fromText = switchFromWords;
}

ParameterBool& ParameterBool::operator= (bool newValue)
{
    if (get() != newValue) setValueNotifyingHost (newValue ? 1.0f : 0.0f);
    return *this;
}

//==============================================================================
namespace
{
// Whole steps from start to end, evenly over 0..1, each value rounded to its step.
float wholeStep (float start, float end, float v) { return (float) roundToInt (std::clamp (v, start, end)); }

Range<float> choiceRange (std::size_t count)
{
    Range<float> r (0.0f, (float) count - 1.0f,
                    [] (float, float end, float place) { return std::clamp (place * end, 0.0f, end); },
                    [] (float, float end, float v) { return std::clamp (v / end, 0.0f, 1.0f); },
                    wholeStep);
    r.interval = 1.0f;
    return r;
}

Range<float> intRange (int minValue, int maxValue)
{
    Range<float> r ((float) minValue, (float) maxValue,
                    [] (float start, float end, float place) { return std::clamp (place * (end - start) + start, start, end); },
                    [] (float start, float end, float v) { return std::clamp ((v - start) / (end - start), 0.0f, 1.0f); },
                    wholeStep);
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
            const auto found = std::find (choices.begin(), choices.end(), text);
            return found == choices.end() ? -1 : (int) (found - choices.begin());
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
