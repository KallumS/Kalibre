/*
    kf::audio gain helpers - decibels to a level, and a level smoothed from
    one value to the next over a set time, Kalibre's own (stage 6, decision
    0199, layer 3). docs/framework/gain.md explains them.

    The same sums as JUCE's Decibels::decibelsToGain and its linear
    SmoothedValue, step for step, so a fader moved onto them sounds the same
    to the last bit (the app test compares them on random changes).

    No JUCE. Smoothed is the audio thread's: no allocation, no locks.
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace kf::audio
{

// A level in decibels as a gain; at or below minusInfinityDb, silence (JUCE's default -100).
template <typename T>
T decibelsToGain (T decibels, T minusInfinityDb = T (-100))
{
    return decibels > minusInfinityDb ? std::pow (T (10.0), decibels * T (0.05)) : T();
}

// A gain as decibels; silence (or below minusInfinityDb) gives minusInfinityDb. JUCE's
// Decibels::gainToDecibels: log10 in the type's own precision, then times 20.
template <typename T>
T gainToDecibels (T gain, T minusInfinityDb = T (-100))
{
    return gain > T() ? std::max (minusInfinityDb, static_cast<T> (std::log10 (gain)) * T (20.0)) : minusInfinityDb;
}

// A value moved to each new target in a straight line over a set number of
// samples (JUCE's LinearSmoothedValue).
template <typename T>
class Smoothed
{
public:
    Smoothed() = default;
    explicit Smoothed (T initial) : current (initial), target (initial) {}

    // The ramp's length: rampSeconds at this rate (rounded down), or in samples.
    void reset (double sampleRate, double rampSeconds) { reset ((int) std::floor (rampSeconds * sampleRate)); }
    void reset (int samples)
    {
        stepsToTarget = samples;
        setCurrentAndTargetValue (target);
    }

    void setCurrentAndTargetValue (T value)
    {
        target = current = value;
        countdown = 0;
    }

    // A new target, from where it is now; the same target again changes nothing.
    void setTargetValue (T value)
    {
        if (nearlyEqual (value, target)) return;
        if (stepsToTarget <= 0) { setCurrentAndTargetValue (value); return; }
        target = value;
        countdown = stepsToTarget;
        step = (target - current) / (T) countdown;
    }

    T getNextValue()
    {
        if (countdown <= 0) return target;
        --countdown;
        if (countdown > 0) current += step;
        else current = target;
        return current;
    }

    bool isSmoothing() const noexcept { return countdown > 0; }
    T getCurrentValue() const noexcept { return current; }
    T getTargetValue() const noexcept { return target; }

private:
    T current = 0, target = 0, step = 0;
    int countdown = 0, stepsToTarget = 0;

    // JUCE's approximatelyEqual: within the smallest normal number, or a part in epsilon.
    static bool nearlyEqual (T a, T b)
    {
        if (! (std::isfinite (a) && std::isfinite (b))) return a == b;
        const T diff = std::abs (a - b);
        return diff <= std::numeric_limits<T>::min()
            || diff <= std::numeric_limits<T>::epsilon() * std::max (std::abs (a), std::abs (b));
    }
};

} // namespace kf::audio
