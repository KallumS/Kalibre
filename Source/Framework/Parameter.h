/*
    kf::audio parameters - a device's knobs, switches and choices as the host
    sees them, Kalibre's own (stage 6, decision 0199, layer 3).
    docs/framework/parameter.md explains them in full.

    A parameter's value is a number from 0 to 1 (the host's); each kind maps
    it to its own (a float's range with its interval and skew, a switch, a
    choice, a whole number) and says it in words. The same rules, sums and
    words as JUCE's AudioProcessorParameter, RangedAudioParameter,
    AudioParameterFloat, Bool, Choice and Int and its NormalisableRange,
    so a device moved onto them keeps its sound, its saved songs and its
    automation (the app test compares them on random values and words).

    Until the hosts are Kalibre's own, a processor of Kalibre's own shows
    them to JUCE through kal::OwnProcessor's stand-ins.

    No JUCE. getValue and setValue may be called from the audio thread (an
    atomic); listeners are told on the thread that changed it.
*/

#pragma once

#include "Text.h"

#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace kf::audio
{

// JUCE's roundToInt: to the nearest whole number, halves to even.
inline int roundToInt (double v) noexcept { return (int) std::nearbyint (v); }

// A range of values and how 0..1 maps onto it: an interval to snap to, a skew (JUCE's
// NormalisableRange), or the three mappings given as functions.
template <typename T>
struct Range
{
    using Remap = std::function<T (T start, T end, T value)>;

    Range() = default;
    Range (T s, T e) : start (s), end (e) {}
    Range (T s, T e, T i) : start (s), end (e), interval (i) {}
    Range (T s, T e, T i, T k, bool symmetric = false) : start (s), end (e), interval (i), skew (k), symmetricSkew (symmetric) {}
    Range (T s, T e, Remap from0To1, Remap to0To1, Remap snap = {})
        : start (s), end (e), from (std::move (from0To1)), to (std::move (to0To1)), snapper (std::move (snap)) {}

    T convertTo0to1 (T v) const
    {
        if (to) return clamp01 (to (start, end, v));
        const T proportion = clamp01 ((v - start) / (end - start));
        if (skew == T (1)) return proportion;
        if (! symmetricSkew) return std::pow (proportion, skew);
        const T distanceFromMiddle = T (2) * proportion - T (1);
        return (T (1) + std::pow (std::abs (distanceFromMiddle), skew) * (distanceFromMiddle < T() ? T (-1) : T (1))) / T (2);
    }

    T convertFrom0to1 (T proportion) const
    {
        proportion = clamp01 (proportion);
        if (from) return from (start, end, proportion);
        if (! symmetricSkew)
        {
            if (skew != T (1) && proportion > T()) proportion = std::exp (std::log (proportion) / skew);
            return start + (end - start) * proportion;
        }
        T distanceFromMiddle = T (2) * proportion - T (1);
        if (skew != T (1) && distanceFromMiddle != T (0))
            distanceFromMiddle = std::exp (std::log (std::abs (distanceFromMiddle)) / skew) * (distanceFromMiddle < T() ? T (-1) : T (1));
        return start + (end - start) / T (2) * (T (1) + distanceFromMiddle);
    }

    T snapToLegalValue (T v) const
    {
        if (snapper) return snapper (start, end, v);
        if (interval > T()) v = start + interval * std::floor ((v - start) / interval + T (0.5));
        return (v <= start || end <= start) ? start : (v >= end ? end : v);
    }

    // The skew that puts this value in the middle (JUCE's setSkewForCentre).
    void setSkewForCentre (T centre)
    {
        symmetricSkew = false;
        skew = std::log (T (0.5)) / std::log ((centre - start) / (end - start));
    }

    T start = 0, end = 1, interval = 0, skew = 1;
    bool symmetricSkew = false;

private:
    Remap from, to, snapper;
    static T clamp01 (T v) { return v < T (0) ? T (0) : (T (1) < v ? T (1) : v); }
};

// A parameter's extras (JUCE's AudioProcessorParameterWithIDAttributes).
struct ParameterAttributes
{
    String label;              // its unit, after the number ("dB", "Hz")
    bool automatable = true;
    bool meta = false;         // changes others
    bool inverted = false;     // drawn the other way up
};

// What every parameter answers (JUCE's AudioProcessorParameterWithID).
class Parameter
{
public:
    // Told when its value or a gesture (a knob grabbed, let go) changes, by its index.
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void parameterValueChanged (int index, float newValue) = 0;
        virtual void parameterGestureChanged (int index, bool gestureIsStarting) = 0;
    };

    using Attributes = ParameterAttributes;

    Parameter (String id, int versionHint, String name, Attributes a = {})
        : paramID (std::move (id)), version (versionHint), name (std::move (name)), attributes (std::move (a)) {}
    virtual ~Parameter() = default;

    // The host's 0..1.
    virtual float getValue() const = 0;
    virtual void setValue (float newValue) = 0;
    virtual float getDefaultValue() const = 0;
    virtual String getText (float normalisedValue, int maximumLength) const { (void) maximumLength; return String (normalisedValue, 2); }
    virtual float getValueForText (const String& text) const = 0;
    virtual int getNumSteps() const { return defaultNumSteps(); }
    virtual bool isDiscrete() const { return false; }
    virtual bool isBoolean() const { return false; }

    const String& getParameterID() const noexcept { return paramID; }
    int getVersionHint() const noexcept { return version; }
    // Cut to the length asked for (a hosted plug-in's may give its whole name, as JUCE's hosting does).
    virtual String getName (int maximumLength) const { return maximumLength > 0 ? name.substring (0, maximumLength) : name; }
    const String& getName() const noexcept { return name; }
    const String& getLabel() const noexcept { return attributes.label; }
    bool isAutomatable() const noexcept { return attributes.automatable; }
    bool isMetaParameter() const noexcept { return attributes.meta; }
    bool isOrientationInverted() const noexcept { return attributes.inverted; }
    String getCurrentValueAsText() const { return getText (getValue(), 1024); }
    // Each step's words, for a discrete one (JUCE's getAllValueStrings).
    virtual std::vector<String> getAllValueStrings() const;

    // Its place in its processor's list, set once when it's added.
    int getParameterIndex() const noexcept { return index; }
    void setParameterIndex (int i) noexcept { index = i; }

    // Set and tell everyone listening (a change the musician or a host made).
    void setValueNotifyingHost (float newValue);
    void beginChangeGesture();
    void endChangeGesture();
    void sendValueChangedMessageToListeners (float newValue);
    void addListener (Listener*);
    void removeListener (Listener*);
    // Told last, after the others: whoever holds the processor (JUCE's setOwner).
    void setOwner (Listener* l) noexcept { owner = l; }

    static constexpr int defaultNumSteps() noexcept { return 0x7fffffff; }

protected:
    // A plug-in's own renamed (a VST3's titles changed): on the message thread.
    void setNameAndLabel (String newName, String newLabel) { name = std::move (newName); attributes.label = std::move (newLabel); }

private:
    String paramID;
    int version = 0;
    String name;
    Attributes attributes;
    int index = -1;
    std::recursive_mutex lock;
    std::vector<Listener*> listeners;
    Listener* owner = nullptr;
};

// One whose value lives in a range (JUCE's RangedAudioParameter).
class RangedParameter : public Parameter
{
public:
    using Parameter::Parameter;
    virtual const Range<float>& getNormalisableRange() const = 0;
    int getNumSteps() const override;
    float convertTo0to1 (float v) const { const auto& r = getNormalisableRange(); return r.convertTo0to1 (r.snapToLegalValue (v)); }
    float convertFrom0to1 (float v) const
    {
        const auto& r = getNormalisableRange();
        return r.snapToLegalValue (r.convertFrom0to1 (v < 0.0f ? 0.0f : (1.0f < v ? 1.0f : v)));
    }
};

// A knob: any value in its range (JUCE's AudioParameterFloat).
class ParameterFloat : public RangedParameter
{
public:
    using ToText = std::function<String (float value, int maximumLength)>;
    using FromText = std::function<float (const String&)>;
    ParameterFloat (String id, int versionHint, String name, Range<float>, float defaultValue,
                    Attributes = {}, ToText = {}, FromText = {});
    // From min to max in steps of 0.01.
    ParameterFloat (String id, int versionHint, String name, float minValue, float maxValue, float defaultValue);

    float get() const noexcept { return value.load(); }
    operator float() const noexcept { return get(); }
    ParameterFloat& operator= (float newValue);

    float getValue() const override { return convertTo0to1 (value.load()); }
    void setValue (float v) override { value = convertFrom0to1 (v); }
    float getDefaultValue() const override { return convertTo0to1 (valueDefault); }
    int getNumSteps() const override { return Parameter::getNumSteps(); }   // JUCE's says "continuous" whatever its interval
    String getText (float v, int length) const override { return toText (convertFrom0to1 (v), length); }
    float getValueForText (const String& text) const override { return convertTo0to1 (fromText (text)); }
    const Range<float>& getNormalisableRange() const override { return range; }

    Range<float> range;

private:
    std::atomic<float> value;
    const float valueDefault;
    ToText toText;
    FromText fromText;
};

// A switch (JUCE's AudioParameterBool).
class ParameterBool : public RangedParameter
{
public:
    using ToText = std::function<String (bool value, int maximumLength)>;
    using FromText = std::function<bool (const String&)>;
    ParameterBool (String id, int versionHint, String name, bool defaultValue, Attributes = {}, ToText = {}, FromText = {});

    bool get() const noexcept { return value.load() >= 0.5f; }
    operator bool() const noexcept { return get(); }
    ParameterBool& operator= (bool newValue);

    float getValue() const override { return value.load(); }
    void setValue (float v) override { value = v; }
    float getDefaultValue() const override { return valueDefault ? 1.0f : 0.0f; }
    int getNumSteps() const override { return 2; }
    bool isDiscrete() const override { return true; }
    bool isBoolean() const override { return true; }
    String getText (float v, int length) const override { return toText (v >= 0.5f, length); }
    float getValueForText (const String& text) const override { return fromText (text) ? 1.0f : 0.0f; }
    const Range<float>& getNormalisableRange() const override { return range; }

private:
    const Range<float> range { 0.0f, 1.0f, 1.0f };
    std::atomic<float> value;
    const bool valueDefault;
    ToText toText;
    FromText fromText;
};

// One of a list (JUCE's AudioParameterChoice).
class ParameterChoice : public RangedParameter
{
public:
    using ToText = std::function<String (int index, int maximumLength)>;
    using FromText = std::function<int (const String&)>;
    ParameterChoice (String id, int versionHint, String name, std::vector<String> choices, int defaultIndex,
                     Attributes = {}, ToText = {}, FromText = {});

    int getIndex() const noexcept { return roundToInt (value.load()); }
    String getCurrentChoiceName() const { return choiceAt (getIndex()); }
    // A choice's words, or none outside the list (as JUCE's StringArray answers).
    String choiceAt (int i) const { return i >= 0 && i < (int) choices.size() ? choices[(size_t) i] : String(); }
    operator int() const noexcept { return getIndex(); }
    ParameterChoice& operator= (int newValue);

    float getValue() const override { return convertTo0to1 (value.load()); }
    void setValue (float v) override { value = convertFrom0to1 (v); }
    float getDefaultValue() const override { return defaultValue; }
    int getNumSteps() const override { return (int) choices.size(); }
    bool isDiscrete() const override { return true; }
    String getText (float v, int length) const override { return toText ((int) convertFrom0to1 (v), length); }
    float getValueForText (const String& text) const override { return convertTo0to1 ((float) fromText (text)); }
    const Range<float>& getNormalisableRange() const override { return range; }

    const std::vector<String> choices;

private:
    const Range<float> range;
    std::atomic<float> value;
    const float defaultValue;
    ToText toText;
    FromText fromText;
};

// A whole number (JUCE's AudioParameterInt).
class ParameterInt : public RangedParameter
{
public:
    using ToText = std::function<String (int value, int maximumLength)>;
    using FromText = std::function<int (const String&)>;
    ParameterInt (String id, int versionHint, String name, int minValue, int maxValue, int defaultValue,
                  Attributes = {}, ToText = {}, FromText = {});

    int get() const noexcept { return roundToInt (value.load()); }
    operator int() const noexcept { return get(); }
    ParameterInt& operator= (int newValue);

    float getValue() const override { return convertTo0to1 (value.load()); }
    void setValue (float v) override { value = convertFrom0to1 (v); }
    float getDefaultValue() const override { return defaultValue; }
    int getNumSteps() const override { return ((int) (range.end - range.start)) + 1; }
    String getText (float v, int length) const override { return toText ((int) convertFrom0to1 (v), length); }
    float getValueForText (const String& text) const override { return convertTo0to1 ((float) fromText (text)); }
    const Range<float>& getNormalisableRange() const override { return range; }

private:
    const Range<float> range;
    std::atomic<float> value;
    const float defaultValue;
    ToText toText;
    FromText fromText;
};

} // namespace kf::audio
