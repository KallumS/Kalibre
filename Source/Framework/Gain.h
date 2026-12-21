/*
    kf::audio gain helpers (docs/framework/gain.md), written for Kalibre
    (decision 0201): decibels to a level and back, and a level that glides
    in a straight line to each new target over a set number of samples.

    The arithmetic is held to the values Kalibre has always given, to the last
    bit, by the app tests ("Kalibre's own decibels and smoothed level…"): a
    level of 10 to the power of a twentieth of the decibels, written as times
    0.05; back again, 20 times log10 in the value's own type; a glide's step
    the distance over the samples left, the last sample landing exactly on the
    target.

    Smoothed is the audio thread's: no allocation, no locks.
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace kf::audio
{

// Decibels as a gain; at or below `floorDb` (-100 unless told), silence.
template <typename T>
T decibelsToGain (T decibels, T floorDb = T (-100))
{
    if (! (decibels > floorDb)) return T (0);
    return std::pow (T (10), decibels * T (0.05));
}

// A gain as decibels, never below `floorDb`; silence (or less) is `floorDb`.
template <typename T>
T gainToDecibels (T gain, T floorDb = T (-100))
{
    if (! (gain > T (0))) return floorDb;
    const T decibels = static_cast<T> (std::log10 (gain)) * T (20);
    return decibels < floorDb ? floorDb : decibels;
}

// A value that glides to each new target in a straight line, over a set number of samples.
template <typename T>
class Smoothed
{
public:
    Smoothed() = default;
    explicit Smoothed (T start) : now (start), aim (start) {}

    // How long a glide takes: `seconds` at `sampleRate`, rounded down to whole samples; or in samples.
    void reset (double sampleRate, double seconds) { reset (static_cast<int> (std::floor (seconds * sampleRate))); }
    void reset (int samples)
    {
        glideLength = samples;
        setCurrentAndTargetValue (aim);
    }

    // There at once, no glide.
    void setCurrentAndTargetValue (T value)
    {
        now = aim = value;
        left = 0;
    }

    // Glide from where it is to `value` (a target no different from the one it has changes nothing).
    void setTargetValue (T value)
    {
        if (same (value, aim)) return;
        if (glideLength <= 0) { setCurrentAndTargetValue (value); return; }
        aim = value;
        left = glideLength;
        increment = (aim - now) / static_cast<T> (left);
    }

    // The next sample's value.
    T getNextValue()
    {
        if (left <= 0) return aim;
        now = --left > 0 ? now + increment : aim;
        return now;
    }

    bool isSmoothing() const noexcept   { return left > 0; }
    T getCurrentValue() const noexcept  { return now; }
    T getTargetValue() const noexcept   { return aim; }

private:
    // No different: both the same infinity or NaN, or apart by no more than the type's
    // smallest normal number or a part in its epsilon of the larger.
    static bool same (T a, T b)
    {
        if (! std::isfinite (a) || ! std::isfinite (b)) return a == b;
        const T apart = std::abs (a - b);
        const T larger = std::max (std::abs (a), std::abs (b));
        return apart <= std::numeric_limits<T>::min() || apart <= std::numeric_limits<T>::epsilon() * larger;
    }

    T now = 0, aim = 0, increment = 0;
    int left = 0, glideLength = 0;
};

} // namespace kf::audio
