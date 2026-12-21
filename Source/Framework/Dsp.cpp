/*
    kf::dsp (docs/framework/dsp.md), written for Kalibre (decision 0201) from the
    sums themselves: a Linkwitz-Riley crossover from two state-variable sections,
    an FFT (Apple's vDSP on the Mac, a radix-4 and radix-2 one of Kalibre's own
    elsewhere), and a five-point Lagrange resampler. Held to the samples kept in
    Tests/App/References/juce-gone (crossover, fft, lagrange) to the last bit:
    each sum below is written as one expression where it always has been, since a
    compiler may turn a multiply and an add in one expression into one step.
*/

#include "Dsp.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iterator>

#if defined (__APPLE__)
 #include <Accelerate/Accelerate.h>
#endif

namespace kf::dsp
{

//==============================================================================
// The crossover: two state-variable sections in series, each a high, band and low output
// from its two states. The coefficients: g = tan (pi * cutoff / rate), R2 = root 2 (a
// Butterworth section's damping), h scaling the high output.

namespace
{
template <typename T>
struct SectionOut
{
    T high, band, low;
};

template <typename T>
SectionOut<T> section (T x, T& a, T& b, T g, T R2, T h) noexcept
{
    SectionOut<T> o;
    o.high = (x - (R2 + g) * a - b) * h;
    o.band = g * o.high + a;
    a = g * o.high + o.band;
    o.low = g * o.band + b;
    b = g * o.band + o.low;
    return o;
}
} // namespace

template <typename T>
void LinkwitzRiley<T>::setCutoffFrequency (T hz)
{
    assert (hz > 0 && hz < (T) (rate * 0.5));
    cutoff = hz;
    update();
}

template <typename T>
void LinkwitzRiley<T>::prepare (double sampleRate, int channels)
{
    assert (sampleRate > 0 && channels > 0);
    rate = sampleRate;
    update();
    for (auto* states : { &s1, &s2, &s3, &s4 }) states->assign ((size_t) channels, T (0));
}

template <typename T>
void LinkwitzRiley<T>::reset() noexcept
{
    for (auto* states : { &s1, &s2, &s3, &s4 }) std::fill (states->begin(), states->end(), T (0));
}

template <typename T>
void LinkwitzRiley<T>::update()
{
    constexpr double pi = 3.141592653589793238;
    g = (T) std::tan (pi * cutoff / rate);
    R2 = (T) std::sqrt (2.0);
    h = (T) (1.0 / (1.0 + R2 * g + g * g));
}

// The all-pass is the first section's sum; low and high take the first's low or high
// through the second.
template <typename T>
T LinkwitzRiley<T>::processSample (int channel, T in) noexcept
{
    const auto c = (size_t) channel;
    const auto first = section (in, s1[c], s2[c], g, R2, h);
    if (type == Type::allpass) return first.low - R2 * first.band + first.high;
    const auto second = section (type == Type::lowpass ? first.low : first.high, s3[c], s4[c], g, R2, h);
    return type == Type::lowpass ? second.low : second.high;
}

// Low through both sections; high the all-pass less the low, so the two add up to it.
template <typename T>
void LinkwitzRiley<T>::processSample (int channel, T in, T& low, T& high) noexcept
{
    const auto c = (size_t) channel;
    const auto first = section (in, s1[c], s2[c], g, R2, h);
    const auto second = section (first.low, s3[c], s4[c], g, R2, h);
    low = second.low;
    high = first.low - R2 * first.band + first.high - second.low;
}

template class LinkwitzRiley<float>;
template class LinkwitzRiley<double>;

//==============================================================================
// The FFT. Real data: 2 * size floats, the input in the first half; out come complex
// pairs, interleaved.

using Complex = std::complex<float>;

struct FFT::Engine
{
    virtual ~Engine() = default;
    virtual void perform (const Complex* in, Complex* out, bool inverse) noexcept = 0;
    virtual void realForward (float* data, bool ignoreNegativeFreqs) noexcept = 0;
    virtual void realInverse (float* data) noexcept = 0;

    // One thread at a time: the scratch space is the engine's own.
    struct OneAtATime
    {
        explicit OneAtATime (std::atomic_flag& f) : flag (f) { while (flag.test_and_set (std::memory_order_acquire)) {} }
        ~OneAtATime() { flag.clear (std::memory_order_release); }
        std::atomic_flag& flag;
    };
    std::atomic_flag busy = ATOMIC_FLAG_INIT;
};

namespace
{
#if defined (__APPLE__)
// The Mac's own: vDSP's in-place transforms on interleaved data (a stride of 2), scaled.
// Its real forward transform halves what it gives; it keeps the highest bin's real part
// where DC's imaginary part would be.
struct VdspEngine final : FFT::Engine
{
    explicit VdspEngine (int order) : log2n ((vDSP_Length) order), n (1 << order), setup (vDSP_create_fftsetup (log2n, 2)),
                                      half (0.5f), oneOverN (1.0f / (float) (1 << order)) {}
    ~VdspEngine() override { if (setup != nullptr) vDSP_destroy_fftsetup (setup); }

    static DSPSplitComplex interleaved (Complex* d) noexcept
    {
        auto* f = reinterpret_cast<float*> (d);
        return { f, f + 1 };
    }

    void perform (const Complex* in, Complex* out, bool inverse) noexcept override
    {
        DSPSplitComplex from = interleaved (const_cast<Complex*> (in)), to = interleaved (out);
        vDSP_fft_zop (setup, &from, 2, &to, 2, log2n, inverse ? kFFTDirection_Inverse : kFFTDirection_Forward);
        float scale = inverse ? oneOverN : half * 2.0f;
        vDSP_vsmul ((float*) out, 1, &scale, (float*) out, 1, (vDSP_Length) (n * 2));
    }

    void realForward (float* data, bool ignoreNegativeFreqs) noexcept override
    {
        auto* bins = reinterpret_cast<Complex*> (data);
        DSPSplitComplex split = interleaved (bins);
        data[n] = 0.0f;
        vDSP_fft_zrip (setup, &split, 2, log2n, kFFTDirection_Forward);
        vDSP_vsmul (data, 1, &half, data, 1, (vDSP_Length) (n * 2));
        const int nyquist = n / 2;
        bins[nyquist] = { bins[0].imag(), 0.0 };
        bins[0] = { bins[0].real(), 0.0 };
        if (ignoreNegativeFreqs) return;
        for (int i = nyquist + 1; i < n; ++i) bins[i] = std::conj (bins[n - i]);   // a real input's mirror
    }

    void realInverse (float* data) noexcept override
    {
        auto* bins = reinterpret_cast<Complex*> (data);
        DSPSplitComplex split = interleaved (bins);
        if (n != 1) bins[0] = Complex (bins[0].real(), bins[n / 2].real());   // vDSP's packing
        vDSP_fft_zrip (setup, &split, 2, log2n, kFFTDirection_Inverse);
        vDSP_vsmul (data, 1, &oneOverN, data, 1, (vDSP_Length) (n * 2));
        vDSP_vclr (data + n, 1, (vDSP_Length) n);
    }

    vDSP_Length log2n;
    int n;
    FFTSetup setup;
    float half, oneOverN;
};
#endif

// Kalibre's own, used on Windows and Linux: decimation in time, the size split into
// radix-4 steps and, for an odd power of two, a last radix-2 one. Each step's
// sub-transforms are done first (their inputs every stride-th sample), then combined by
// that step's butterflies with the twiddles e^(-+2 pi i k / n).
class OwnEngine final : public FFT::Engine
{
public:
    explicit OwnEngine (int order) : n (1 << order), forwards (n, false), backwards (n, true), scratch ((size_t) n) {}

    void perform (const Complex* in, Complex* out, bool inverse) noexcept override
    {
        if (n == 1) { *out = *in; return; }
        const OneAtATime one (busy);
        transform (in, out, inverse);
    }

    void realForward (float* data, bool) noexcept override
    {
        if (n == 1) return;
        const OneAtATime one (busy);
        for (int i = 0; i < n; ++i) scratch[(size_t) i] = { data[i], 0 };
        transform (scratch.data(), reinterpret_cast<Complex*> (data), false);
    }

    // The negative frequencies made from the positive (a real signal's mirror), then out
    // come the real parts in the first half and the imaginary parts in the second.
    void realInverse (float* data) noexcept override
    {
        if (n == 1) return;
        const OneAtATime one (busy);
        auto* bins = reinterpret_cast<Complex*> (data);
        for (int i = n / 2; i < n; ++i) bins[i] = std::conj (bins[n - i]);
        transform (bins, scratch.data(), true);
        for (int i = 0; i < n; ++i)
        {
            data[i] = scratch[(size_t) i].real();
            data[i + n] = scratch[(size_t) i].imag();
        }
    }

private:
    struct Plan
    {
        struct Step { int radix, length; };   // a step of `radix`, each sub-transform `length` long

        Plan (int size, bool backwardsToo) : n (size), inverse (backwardsToo), twiddles ((size_t) size)
        {
            makeTwiddles();
            for (int left = n; left > 1;)
            {
                const int radix = left % 4 == 0 ? 4 : 2;
                left /= radix;
                steps.push_back ({ radix, left });
            }
        }

        // The first quarter from cos and sin; the second the first turned a quarter; the
        // second half the first's mirror.
        void makeTwiddles()
        {
            const double turn = (inverse ? 2.0 : -2.0) * 3.141592653589793238 / (double) n;
            const int quarter = n <= 4 ? n : n / 4;
            for (int i = 0; i < quarter; ++i)
                twiddles[(size_t) i] = { (float) std::cos (i * turn), (float) std::sin (i * turn) };
            if (n <= 4) return;
            for (int i = quarter; i < n / 2; ++i)
            {
                const Complex w = twiddles[(size_t) (i - quarter)];
                twiddles[(size_t) i] = inverse ? Complex (-w.imag(), w.real()) : Complex (w.imag(), -w.real());
            }
            twiddles[(size_t) (n / 2)] = { -1.0f, 0.0f };
            for (int i = n / 2; i < n; ++i) twiddles[(size_t) i] = std::conj (twiddles[(size_t) (n - i)]);
        }

        void run (const Complex* in, Complex* out) const noexcept { run (in, out, 1, 0); }

        void run (const Complex* in, Complex* out, int stride, size_t depth) const noexcept
        {
            const Step step = steps[depth];
            for (int r = 0; r < step.radix; ++r)
            {
                if (step.length == 1) out[r] = in[r * stride];
                else run (in + r * stride, out + r * step.length, stride * step.radix, depth + 1);
            }
            if (step.radix == 2) radix2 (out, stride, step.length);
            else radix4 (out, stride, step.length);
        }

        void radix2 (Complex* d, int stride, int m) const noexcept
        {
            for (int k = 0; k < m; ++k)
            {
                Complex t = d[k + m];
                t *= twiddles[(size_t) (k * stride)];
                d[k + m] = d[k] - t;
                d[k] += t;
            }
        }

        void radix4 (Complex* d, int stride, int m) const noexcept
        {
            for (int k = 0; k < m; ++k)
            {
                Complex* x = d + k;
                const Complex a = x[m] * twiddles[(size_t) (k * stride)];
                const Complex b = x[2 * m] * twiddles[(size_t) (k * stride * 2)];
                const Complex c = x[3 * m] * twiddles[(size_t) (k * stride * 3)];
                Complex sum = a;    sum += c;
                Complex diff = a;   diff -= c;
                Complex even = x[0]; even -= b;

                x[0] += b;
                x[2 * m] = x[0];
                x[2 * m] -= sum;
                x[0] += sum;
                // diff turned a quarter, one way or the other by direction.
                const Complex plus { even.real() + diff.imag(), even.imag() - diff.real() };
                const Complex minus { even.real() - diff.imag(), even.imag() + diff.real() };
                x[m] = inverse ? minus : plus;
                x[3 * m] = inverse ? plus : minus;
            }
        }

        const int n;
        const bool inverse;
        std::vector<Complex> twiddles;
        std::vector<Step> steps;
    };

    void transform (const Complex* in, Complex* out, bool inverse) const noexcept
    {
        if (n == 1) { *out = *in; return; }
        if (! inverse)
        {
            forwards.run (in, out);
            return;
        }
        backwards.run (in, out);
        const float scale = 1.0f / (float) n;
        for (int i = 0; i < n; ++i) out[i] *= scale;
    }

    const int n;
    const Plan forwards, backwards;
    std::vector<Complex> scratch;
};
} // namespace

FFT::FFT (int order, bool ownEverywhere) : size (1 << order)
{
   #if defined (__APPLE__)
    if (! ownEverywhere)
    {
        engine = std::make_unique<VdspEngine> (order);
        return;
    }
   #endif
    (void) ownEverywhere;
    engine = std::make_unique<OwnEngine> (order);
}

FFT::~FFT() = default;

void FFT::perform (const Complex* in, Complex* out, bool inverse) const noexcept { engine->perform (in, out, inverse); }
void FFT::performRealOnlyForwardTransform (float* data, bool ignoreNegativeFreqs) const noexcept { engine->realForward (data, ignoreNegativeFreqs); }
void FFT::performRealOnlyInverseTransform (float* data) const noexcept { engine->realInverse (data); }

// Each bin's magnitude in the first half (or up to the middle bin), then zeros.
void FFT::performFrequencyOnlyForwardTransform (float* data, bool ignoreNegativeFreqs) const noexcept
{
    if (size == 1) return;
    performRealOnlyForwardTransform (data, ignoreNegativeFreqs);
    const auto* bins = reinterpret_cast<const Complex*> (data);
    const int count = ignoreNegativeFreqs ? size / 2 + 1 : size;
    for (int i = 0; i < count; ++i) data[i] = std::abs (bins[i]);
    std::fill (data + count, data + size * 2, 0.0f);
}

//==============================================================================
// The Lagrange resampler: each output sample a curve through the five latest inputs, at
// `offset` between them. Input k's weight is the product, over the other four j, of
// (j - 2 - offset) / (j - k), each factor's two parts multiplied first.

namespace
{
template <int k>
float weighted (float input, float offset) noexcept
{
    for (int j = 0; j < 5; ++j)
        if (j != k) input *= ((float) (j - 2) - offset) * (1.0f / (float) (j - k));
    return input;
}

// The five weighted inputs summed in turn, from the oldest. Kept a function of its own, not
// folded into its callers, so whatever a compiler makes of the sums it makes of them alike
// wherever it's called.
#if defined (_MSC_VER)
__declspec (noinline)
#else
__attribute__ ((noinline))
#endif
float curveAt (const float* ring, float offset, int oldest) noexcept
{
    const auto next = [] (int i) { return i == 4 ? 0 : i + 1; };
    float sum = 0.0f;
    sum += weighted<0> (ring[oldest], offset); oldest = next (oldest);
    sum += weighted<1> (ring[oldest], offset); oldest = next (oldest);
    sum += weighted<2> (ring[oldest], offset); oldest = next (oldest);
    sum += weighted<3> (ring[oldest], offset); oldest = next (oldest);
    sum += weighted<4> (ring[oldest], offset);
    return sum;
}
} // namespace

void LagrangeInterpolator::reset() noexcept
{
    std::fill (std::begin (last), std::end (last), 0.0f);
    indexBuffer = 0;
    subSamplePos = 1.0;
}

// Each output: inputs taken in while a whole sample has passed, then the curve at what's
// left of one; `speedRatio` on to the next.
template <typename Combine, typename Push>
void LagrangeInterpolator::run (double speedRatio, float* out, int numOut, Combine combine, Push takeOne)
{
    double position = subSamplePos;
    for (float* end = out + numOut; out != end; ++out, position += speedRatio)
    {
        for (; position >= 1.0; position -= 1.0) takeOne();
        *out = combine (*out, curveAt (last, (float) position, indexBuffer));
    }
    subSamplePos = position;
}

// From `available` inputs: past them, back `wrap` samples (a loop), or zeros (wrap 0).
// Returns how far through the input it got.
template <typename Combine>
int LagrangeInterpolator::runFrom (double speedRatio, const float* in, float* out, int numOut, int available, int wrap, Combine combine)
{
    const float* const start = in;
    bool pastTheEnd = false;
    const auto takeOne = [&]
    {
        if (pastTheEnd)
        {
            push (0.0f);
            return;
        }
        push (*in++);
        if (--available > 0) return;
        if (wrap > 0)
        {
            in -= wrap;
            available += wrap;
        }
        else
            pastTheEnd = true;
    };
    run (speedRatio, out, numOut, combine, takeOne);
    const int used = (int) (in - start);
    return wrap == 0 ? used : (used + wrap) % wrap;
}

namespace
{
const auto replace = [] (float, float v) { return v; };
}

int LagrangeInterpolator::process (double speedRatio, const float* in, float* out, int numOut) noexcept
{
    int used = 0;
    run (speedRatio, out, numOut, replace, [&] { push (in[used++]); });
    return used;
}

int LagrangeInterpolator::process (double speedRatio, const float* in, float* out, int numOut, int available, int wrapAround) noexcept
{
    return runFrom (speedRatio, in, out, numOut, available, wrapAround, replace);
}

int LagrangeInterpolator::processAdding (double speedRatio, const float* in, float* out, int numOut, float gain) noexcept
{
    int used = 0;
    run (speedRatio, out, numOut, [gain] (float old, float v) { return old + gain * v; }, [&] { push (in[used++]); });
    return used;
}

int LagrangeInterpolator::processAdding (double speedRatio, const float* in, float* out, int numOut, int available, int wrapAround, float gain) noexcept
{
    return runFrom (speedRatio, in, out, numOut, available, wrapAround, [gain] (float old, float v) { return old + gain * v; });
}

} // namespace kf::dsp
