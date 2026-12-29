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

SincBank::SincBank (double cut, int phases) : SincBank (cut, phases, half, stopband, middle) {}

SincBank::SincBank (double cut, int phases, double crossings, double down, double slope)
    : tapCount (2 * (int) std::ceil (crossings / cut)), phaseCount (phases), weights ((std::size_t) tapCount * (std::size_t) (phases + 1))
{
    const double beta = 0.1102 * (down - 8.7), scale = 1.0 / besselI0 (beta), reach = crossings / cut, fc = cut * slope;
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
    processPart (in, 0, inCount, out, 0, outCount);
}

std::pair<std::int64_t, std::int64_t> Resampler::inputFor (std::int64_t outStart, std::int64_t outCount) const noexcept
{
    const auto at = [this] (std::int64_t i) { return whole > 0 ? i / whole * step + i % whole * step / whole : (std::int64_t) std::floor ((double) i * ratio); };
    const std::int64_t reach = bank->taps();   // more than either side of a sample needs
    return { std::max<std::int64_t> (0, at (outStart) - reach), at (outStart + outCount) + reach };
}

void Resampler::processPart (const float* in, std::int64_t inStart, std::int64_t inCount, float* out, std::int64_t outStart, std::int64_t outCount) const
{
    if (whole == 1 && step == 1)
    {
        for (std::int64_t i = 0; i < outCount; ++i)
        {
            const auto k = outStart + i - inStart;
            out[i] = k >= 0 && k < inCount ? in[k] : 0.0f;
        }
        return;
    }
    const int taps = bank->taps();
    if (whole > 0)
    {
        // Counted in whole numbers, so an hour in it's still exactly in time.
        std::int64_t at = outStart / whole * step + outStart % whole * step / whole - inStart, phase = outStart % whole * step % whole;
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
        const double p = (double) (outStart + i) * ratio;
        const auto at = (std::int64_t) std::floor (p);
        out[i] = weighted (in, inCount, at - inStart, mixedRow (*bank, p - (double) at, room), taps);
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

//==============================================================================
namespace
{
constexpr int livePhases = 512, stepsPerOctave = 12;
constexpr double fineReach = 32, lightReach = 12;
constexpr int mostTaps = 2 * ((int) fineReach * 2 + 1);

// The banks for reading at 1 to 2 times the speed: slower is the first. Their slopes start a
// little under the highest frequency and end a little over it, where nothing's heard.
std::vector<SincBank> liveBanks (double reach, double down)
{
    std::vector<SincBank> banks;
    banks.reserve (stepsPerOctave + 1);
    for (int k = 0; k <= stepsPerOctave; ++k) banks.emplace_back (std::exp2 (-(double) k / stepsPerOctave), livePhases, reach, down, 0.955);
    return banks;
}

// Every other sample, what's too high for that taken out first: nearly half the weights are nothing.
std::vector<float> octaveLower (const float* in, std::int64_t count)
{
    static const std::vector<float> side = []   // the weights 1, 3, 5... samples away
    {
        std::vector<float> w;
        const double beta = 0.1102 * (100.0 - 8.7), scale = 1.0 / besselI0 (beta);
        constexpr int reach = 64;
        double sum = 0.5;
        std::vector<double> all;
        for (int d = 1; d < reach; d += 2)
        {
            const double x = (double) d / reach;
            all.push_back (std::sin (pi * d * 0.5) / (pi * d) * besselI0 (beta * std::sqrt (1.0 - x * x)) * scale);
            sum += 2.0 * all.back();
        }
        for (const double v : all) w.push_back ((float) (v / sum));
        w.push_back ((float) (0.5 / sum));   // the middle's, last
        return w;
    }();
    const int pairs = (int) side.size() - 1;
    std::vector<float> out ((std::size_t) ((count + 1) / 2));
    const auto at = [in, count] (std::int64_t i) { return i >= 0 && i < count ? in[i] : 0.0f; };
    for (std::int64_t o = 0; o < (std::int64_t) out.size(); ++o)
    {
        const auto m = o * 2;
        float v = side.back() * at (m);
        if (m >= pairs * 2 && m + pairs * 2 < count)
            for (int k = 0; k < pairs; ++k) v += side[(std::size_t) k] * (in[m - 1 - 2 * k] + in[m + 1 + 2 * k]);
        else
            for (int k = 0; k < pairs; ++k) v += side[(std::size_t) k] * (at (m - 1 - 2 * k) + at (m + 1 + 2 * k));
        out[(std::size_t) o] = v;
    }
    return out;
}
} // namespace

void LiveReader::prepare (const float* const* in, int channels, std::int64_t count)
{
    static const auto fineBanks = liveBanks (fineReach, 90.0), lightBanks = liveBanks (lightReach, 65.0);
    fine = &fineBanks;
    light = &lightBanks;
    levels.clear();
    copies.clear();
    levels.push_back ({ { in, in + channels }, count });
    copies.reserve ((std::size_t) channels * 7);
    // To seven octaves up, or till there's hardly any left.
    for (int octave = 1; octave <= 7 && levels.back().count > 64; ++octave)
    {
        Level next { {}, (levels.back().count + 1) / 2 };
        for (int c = 0; c < channels; ++c)
        {
            copies.push_back (octaveLower (levels.back().in[(std::size_t) c], levels.back().count));
            next.in.push_back (copies.back().data());
        }
        levels.push_back (std::move (next));
    }
}

void LiveReader::clear()
{
    levels.clear();
    copies.clear();
}

void LiveReader::read (double position, double speed, float* out, Quality quality, double loopFrom) const noexcept
{
    if (levels.empty()) return;
    speed = std::abs (speed);
    std::size_t octave = 0;
    double here = position, from = loopFrom;
    while (speed >= 2.0 && octave + 1 < levels.size()) { speed *= 0.5; here *= 0.5; from *= 0.5; ++octave; }
    const auto& level = levels[octave];
    const auto channels = level.in.size();
    const auto at = (std::int64_t) std::floor (here);
    const double f = here - (double) at;
    if (octave == 0 && std::abs (speed - 1.0) < 1.0e-9 && (f < 1.0e-6 || f > 1.0 - 1.0e-6))
    {
        const auto k = at + (f > 0.5 ? 1 : 0);
        if (k < level.count || loopFrom < 0)   // at its own speed and on a sample, that sample itself
        {
            for (std::size_t c = 0; c < channels; ++c) out[c] = k >= 0 && k < level.count ? level.in[c][k] : 0.0f;
            return;
        }
    }
    const auto& banks = quality == Quality::fine ? *fine : *light;
    const int step = speed <= 1.0 + 1.0e-9 ? 0 : std::min (stepsPerOctave, (int) std::ceil (std::log2 (speed) * stepsPerOctave - 1.0e-6));
    const auto& bank = banks[(std::size_t) step];
    const int taps = bank.taps();
    const double place = f * livePhases;
    const int phase = std::min ((int) place, livePhases - 1);
    const float t = (float) (place - phase);
    const auto *a = bank.row (phase), *b = bank.row (phase + 1);
    float row[mostTaps];
    for (int k = 0; k < taps; ++k) row[k] = a[k] + (b[k] - a[k]) * t;
    for (std::size_t c = 0; c < channels; ++c) out[c] = weighted (level.in[c], level.count, at, row, taps);

    // Past an end of a sound that goes round: the other end's, between its samples when it must be.
    const std::int64_t first = at - (taps / 2 - 1);
    const double end = (double) levels[0].count * std::exp2 (-(double) octave), round = end - from;
    if (loopFrom < 0 || round < 1.0 || (first >= 0 && first + taps <= level.count)) return;
    for (int k = 0; k < taps; ++k)
    {
        const auto i = first + k;
        if (i >= 0 && i < level.count) continue;
        double p = (double) i;
        p = i < 0 ? p + round * std::ceil (-p / round) : from + std::fmod (p - from, round);
        const auto j = (std::int64_t) std::floor (p);
        const auto g = (float) (p - (double) j);
        for (std::size_t c = 0; c < channels; ++c)
        {
            const auto* x = level.in[c];
            const auto s = [x, &level] (std::int64_t n) { return n >= 0 && n < level.count ? x[n] : 0.0f; };
            const float y0 = s (j - 1), y1 = s (j), y2 = s (j + 1), y3 = s (j + 2);
            const float v = y1 + 0.5f * g * (y2 - y0 + g * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + g * (3.0f * (y1 - y2) + y3 - y0)));
            out[c] += row[k] * v;
        }
    }
}

} // namespace kf::dsp
