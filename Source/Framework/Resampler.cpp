// kf::dsp's resampler (docs/framework/dsp.md; decision 0218).

#include "Resampler.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace kf::dsp
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr double stopband = 120.0;              // dB
constexpr int half = 96;                        // zero crossings each side
// The middle of the slope, so that its foot is at the highest frequency there can be: the
// slope is (stopband - 8) / (2.285 * taps) radians wide (Kaiser).
const double middle = 1.0 - (stopband - 8.0) / (2.285 * 2.0 * half) / pi * 0.5;

double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    const double q = x * x * 0.25;
    for (int k = 1; term > sum * 1.0e-17; ++k)
    {
        term *= q / ((double) k * (double) k);
        sum += term;
    }
    return sum;
}

// Sixteen sums side by side, so the compiler can do several at once; floats hold them, as
// 192 products of floats round to well under what the filter itself leaves.
float dot (const float* a, const float* b, int n) noexcept
{
    float lanes[16] {};
    int i = 0;
    for (; i + 16 <= n; i += 16)
        for (int k = 0; k < 16; ++k) lanes[k] += a[i + k] * b[i + k];
    double sum = 0;
    for (float v : lanes) sum += v;
    for (; i < n; ++i) sum += (double) a[i] * b[i];
    return (float) sum;
}

// The weighted sum about in[at], `row` starting taps / 2 - 1 samples before it; silence past the ends.
float weighted (const float* in, std::int64_t count, std::int64_t at, const float* row, int taps) noexcept
{
    const std::int64_t first = at - (taps / 2 - 1);
    const auto from = std::max<std::int64_t> (0, -first), to = std::min<std::int64_t> (taps, count - first);
    if (to <= from) return 0.0f;
    return dot (in + first + from, row + from, (int) (to - from));
}
} // namespace

SincBank::SincBank (double cut, int phases)
    : tapCount (2 * (int) std::ceil (half / cut)), phaseCount (phases), weights ((std::size_t) tapCount * (std::size_t) (phases + 1))
{
    const double beta = 0.1102 * (stopband - 8.7), scale = 1.0 / besselI0 (beta), reach = half / cut, fc = cut * middle;
    std::vector<double> line ((std::size_t) tapCount);
    for (int p = 0; p <= phases; ++p)
    {
        double sum = 0;
        for (int k = 0; k < tapCount; ++k)
        {
            const double x = (double) p / phases + tapCount / 2 - 1 - k, w = x / reach;
            const double a = pi * x * fc;
            const double v = std::abs (w) >= 1.0 ? 0.0 : (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a) * besselI0 (beta * std::sqrt (1.0 - w * w)) * scale;
            line[(std::size_t) k] = v;
            sum += v;
        }
        // Each row adds up to one: a steady level is that level still.
        auto* to = weights.data() + (std::size_t) p * (std::size_t) tapCount;
        for (int k = 0; k < tapCount; ++k) to[k] = (float) (line[(std::size_t) k] / sum);
    }
}

namespace
{
constexpr int betweenPhases = 1024;   // when a place falls anywhere: the two rows beside it, mixed

// The row for a place `f` (0 to 1) between two samples, mixed into `room`.
const float* mixedRow (const SincBank& bank, double f, std::vector<float>& room)
{
    const double place = f * bank.phases();
    const int p = std::min ((int) place, bank.phases() - 1);
    const float t = (float) (place - p);
    const auto* a = bank.row (p);
    if (t == 0.0f) return a;
    const auto* b = bank.row (p + 1);
    const int n = bank.taps();
    room.resize ((std::size_t) n);
    auto* o = room.data();
    for (int k = 0; k < n; ++k) o[k] = a[k] + (b[k] - a[k]) * t;
    return o;
}
} // namespace

Resampler::Resampler (double inRate, double outRate) : ratio (inRate / outRate)
{
    const auto a = std::llround (inRate), b = std::llround (outRate);
    if (a > 0 && b > 0 && std::abs (inRate - (double) a) < 1.0e-6 && std::abs (outRate - (double) b) < 1.0e-6)
        if (const auto g = std::gcd (a, b); b / g <= 2048)
        {
            step = a / g;
            whole = b / g;
        }
    bank = std::make_unique<SincBank> (std::min (1.0, 1.0 / ratio), whole > 0 ? (int) whole : betweenPhases);
}

std::int64_t Resampler::outputFor (std::int64_t in) const noexcept
{
    return whole > 0 ? (in * whole + step - 1) / step : (std::int64_t) std::ceil ((double) in / ratio);
}

void Resampler::process (const float* in, std::int64_t inCount, float* out, std::int64_t outCount) const
{
    if (whole == 1 && step == 1)
    {
        for (std::int64_t i = 0; i < outCount; ++i) out[i] = i < inCount ? in[i] : 0.0f;
        return;
    }
    const int taps = bank->taps();
    if (whole > 0)
    {
        // Counted in whole numbers, so an hour in it's still exactly in time.
        std::int64_t at = 0, phase = 0;
        for (std::int64_t i = 0; i < outCount; ++i)
        {
            out[i] = weighted (in, inCount, at, bank->row ((int) phase), taps);
            phase += step;
            at += phase / whole;
            phase %= whole;
        }
        return;
    }
    std::vector<float> room;
    for (std::int64_t i = 0; i < outCount; ++i)
    {
        const double p = (double) i * ratio;
        const auto at = (std::int64_t) std::floor (p);
        out[i] = weighted (in, inCount, at, mixedRow (*bank, p - (double) at, room), taps);
    }
}

void VarispeedReader::read (const float* const* in, int channels, std::int64_t inCount, double position, double speed, float* out)
{
    const auto at = (std::int64_t) std::floor (position);
    const double f = position - (double) at;
    speed = std::min (std::abs (speed), 16.0);
    // At its own speed and on a sample, that sample itself.
    if (std::abs (speed - 1.0) < 1.0e-9 && (f < 1.0e-6 || f > 1.0 - 1.0e-6))
    {
        const auto k = at + (f > 0.5 ? 1 : 0);
        for (int c = 0; c < channels; ++c) out[c] = k >= 0 && k < inCount ? in[c][k] : 0.0f;
        return;
    }
    // Faster, what's too high for it is taken out first: by the step at or above the speed.
    const int key = speed <= 1.0 + 1.0e-9 ? 0 : (int) std::ceil (std::log2 (speed) * 24.0 - 1.0e-9);
    auto& bank = banks[key];
    if (bank == nullptr) bank = std::make_unique<SincBank> (std::exp2 (-key / 24.0), betweenPhases);
    const auto* row = mixedRow (*bank, f, between);
    for (int c = 0; c < channels; ++c) out[c] = weighted (in[c], inCount, at, row, bank->taps());
}

} // namespace kf::dsp
