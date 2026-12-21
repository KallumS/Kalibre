// Numbers made by chance the same on every system, for tests whose answers are kept
// (0199 layer 7, piece 8). std::mt19937 gives the same numbers everywhere, but
// std::uniform_real_distribution and std::uniform_int_distribution are each standard
// library's own: the Mac's, Linux's and Windows' made different cases from the same seed,
// so no system's answers but the Mac's matched the Mac's kept ones (Build 907).
#pragma once

#include <cstdint>
#include <type_traits>

namespace kal::testing
{
// Even over [lo, hi] for whole numbers, [lo, hi) for the rest: two of the generator's
// 32-bit numbers each time.
template <typename T>
struct Uniform
{
    T lo, hi;
    Uniform (T a, T b) : lo (a), hi (b) {}
    template <typename Generator>
    T operator() (Generator& g) const
    {
        const std::uint64_t first = (std::uint64_t) (g() & 0xffffffffu), second = (std::uint64_t) (g() & 0xffffffffu);
        const std::uint64_t x = (first << 32) | second;
        if constexpr (std::is_integral_v<T>)
        {
            const std::uint64_t span = (std::uint64_t) ((std::int64_t) hi - (std::int64_t) lo) + 1;
            return (T) ((std::int64_t) lo + (std::int64_t) (x % span));
        }
        else
        {
            const double u = (double) (x >> 11) * (1.0 / 9007199254740992.0);
            return (T) ((double) lo + ((double) hi - (double) lo) * u);
        }
    }
};
} // namespace kal::testing
