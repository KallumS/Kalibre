/*
    kf maths helpers - the small sums used everywhere (stage 6, decision
    0199, layer 6). docs/framework/maths.md explains them.

    Each gives the answer Kalibre's kept answers hold, to the bit, where that
    differs from the standard library's:

    - `kf::largest`, `kf::smallest` of two to four values, by value, the
      first kept unless the second is larger (smaller), so a not-a-number
      lands where it always has (not named max and min, which Windows'
      headers may make macros);
    - `kf::limit (lo, hi, v)`: asked in that order, with an answer even when
      the limits are the wrong way round (std::clamp's is undefined);
    - `kf::roundToInt`: to the nearest whole number, halves to even, by
      adding 2^52 + 2^51 and reading the low bits, so even what's out of an
      int's range comes out the same every time;
    - `kf::map`, from 0 to 1 or from one range, to another;
    - `kf::nextPowerOfTwo`; `kf::approximatelyEqual`, with its own
      tolerance; `kf::ignoreUnused`;
    - `kf::pi<T>`, `kf::twoPi<T>`, `kf::halfPi<T>`, `kf::euler<T>`,
      `kf::sqrt2<T>`, from long-double literals;
    - `kf::Random`, the 48-bit linear congruential generator Java's Random
      also uses (multiplier 0x5DEECE66D, add 11), number for number from the
      same seed (the built-in instruments' noise and every sound fingerprint
      depend on it); `Random::system()` one per thread, seeded from the clock.

    Pure: no allocation; safe on the audio thread (but `Random`'s seeding
    from the clock, which reads the time).
*/

#pragma once

#include <atomic>
#include <cmath>
#include <type_traits>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <limits>

namespace kf
{

template <typename T> constexpr T largest (T a, T b) { return a < b ? b : a; }
template <typename T> constexpr T largest (T a, T b, T c) { return a < b ? (b < c ? c : b) : (a < c ? c : a); }
template <typename T> constexpr T largest (T a, T b, T c, T d) { return kf::largest (a, kf::largest (b, c, d)); }
template <typename T> constexpr T smallest (T a, T b) { return b < a ? b : a; }
template <typename T> constexpr T smallest (T a, T b, T c) { return b < a ? (c < b ? c : b) : (c < a ? c : a); }
template <typename T> constexpr T smallest (T a, T b, T c, T d) { return kf::smallest (a, kf::smallest (b, c, d)); }

// Below lo, lo; above hi, hi; else v (asked in that order).
template <typename T>
constexpr T limit (T lo, T hi, T v) noexcept { return v < lo ? lo : (hi < v ? hi : v); }

// To the nearest, halves to even: 2^52 + 2^51 added, so the double's low bits hold the whole number.
template <typename T>
inline int roundToInt (T value) noexcept
{
    const double n = (double) value + 6755399441055744.0;
    std::int64_t bits;
    std::memcpy (&bits, &n, sizeof bits);
    return (int) (std::uint32_t) (bits & 0xffffffff);
}
inline int roundToInt (int value) noexcept { return value; }

// From 0 to 1 onto a range, or from one range onto another.
template <typename T>
constexpr T map (T value0To1, T targetMin, T targetMax) { return targetMin + value0To1 * (targetMax - targetMin); }
template <typename T>
T map (T sourceValue, T sourceMin, T sourceMax, T targetMin, T targetMax)
{
    return targetMin + ((targetMax - targetMin) * (sourceValue - sourceMin)) / (sourceMax - sourceMin);
}

// Equal within the smallest normal number,
// or a float's (a double's) step times the larger of the two; not finite, exactly equal.
template <typename T>
bool approximatelyEqual (T a, T b) noexcept
{
    if constexpr (std::is_floating_point_v<T>)
    {
        if (! (std::isfinite (a) && std::isfinite (b))) return a == b;
        const auto diff = std::abs (a - b);
        return diff <= std::numeric_limits<T>::min()
            || diff <= std::numeric_limits<T>::epsilon() * kf::largest (std::abs (a), std::abs (b));
    }
    else return a == b;
}

// A value deliberately not used.
template <typename... T>
constexpr void ignoreUnused (const T&...) noexcept {}

inline int nextPowerOfTwo (int n) noexcept
{
    --n;
    n |= (n >> 1);
    n |= (n >> 2);
    n |= (n >> 4);
    n |= (n >> 8);
    n |= (n >> 16);
    return n + 1;
}

// The constants, from long-double literals.
template <typename T> inline constexpr T pi = static_cast<T> (3.141592653589793238L);
template <typename T> inline constexpr T twoPi = static_cast<T> (2 * 3.141592653589793238L);
template <typename T> inline constexpr T halfPi = static_cast<T> (3.141592653589793238L / 2);
template <typename T> inline constexpr T euler = static_cast<T> (2.71828182845904523536L);
template <typename T> inline constexpr T sqrt2 = static_cast<T> (1.4142135623730950488L);

// The 48-bit linear congruential generator (Java's Random's), number for number.
class Random
{
public:
    explicit Random (std::int64_t seedValue) noexcept : seed (seedValue) {}
    Random() { setSeedRandomly(); }

    // One per thread, seeded from the clock.
    static Random& system() noexcept
    {
        thread_local Random r;
        return r;
    }

    void setSeed (std::int64_t newSeed) noexcept { seed = newSeed; }
    std::int64_t getSeed() const noexcept { return seed; }

    void setSeedRandomly()
    {
        static std::atomic<std::int64_t> globalSeed { 0 };
        using namespace std::chrono;
        const auto ticks = (std::int64_t) steady_clock::now().time_since_epoch().count();
        const auto wall = (std::int64_t) duration_cast<milliseconds> (system_clock::now().time_since_epoch()).count();
        combineSeed (globalSeed.load() ^ (std::int64_t) (std::intptr_t) this);
        combineSeed (wall & 0xffffffff);
        combineSeed (ticks);
        combineSeed ((std::int64_t) steady_clock::period::den);
        combineSeed (wall);
        globalSeed ^= seed;
    }

    int nextInt() noexcept
    {
        seed = (std::int64_t) ((((std::uint64_t) seed) * 0x5deece66dLL + 11) & 0xffffffffffffLL);
        return (int) (seed >> 16);
    }
    int nextInt (int maxValue) noexcept { return (int) ((((unsigned int) nextInt()) * (std::uint64_t) maxValue) >> 32); }
    int nextInt (int start, int end) noexcept { return start + nextInt (end - start); }   // from start up to (not) end
    std::int64_t nextInt64() noexcept
    {
        const auto hi = (std::uint64_t) (unsigned int) nextInt();
        return (std::int64_t) ((hi << 32) | (std::uint64_t) (unsigned int) nextInt());
    }
    bool nextBool() noexcept { return (nextInt() & 0x40000000) != 0; }
    float nextFloat() noexcept
    {
        const auto result = static_cast<float> (static_cast<std::uint32_t> (nextInt()))
                            / (static_cast<float> (std::numeric_limits<std::uint32_t>::max()) + 1.0f);
        return kf::smallest (result, 1.0f - std::numeric_limits<float>::epsilon());
    }
    double nextDouble() noexcept { return static_cast<std::uint32_t> (nextInt()) / (std::numeric_limits<std::uint32_t>::max() + 1.0); }

private:
    void combineSeed (std::int64_t value) noexcept { seed ^= nextInt64() ^ value; }
    std::int64_t seed = 1;
};

} // namespace kf
