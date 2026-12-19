#include "Dsp.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <cassert>
#include <cmath>
#include <cstring>

#if defined (__APPLE__)
 #include <Accelerate/Accelerate.h>
#endif

namespace kf::dsp
{

//==============================================================================
// The crossover. Every expression is JUCE's own, in its order and its types
// (a float times a float is float, plus 1.0 is double), so the samples agree
// to the last bit.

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
    for (auto* s : { &s1, &s2, &s3, &s4 }) s->resize ((size_t) channels);
    reset();
}

template <typename T>
void LinkwitzRiley<T>::reset() noexcept
{
    for (auto* s : { &s1, &s2, &s3, &s4 })
        for (auto& v : *s) v = (T) 0;
}

template <typename T>
void LinkwitzRiley<T>::update()
{
    constexpr double pi = 3.141592653589793238;
    g  = (T) std::tan (pi * cutoff / rate);
    R2 = (T) std::sqrt (2.0);
    h  = (T) (1.0 / (1.0 + R2 * g + g * g));
}

template <typename T>
T LinkwitzRiley<T>::processSample (int channel, T in) noexcept
{
    const auto c = (size_t) channel;
    auto yH = (in - (R2 + g) * s1[c] - s2[c]) * h;

    auto yB = g * yH + s1[c];
    s1[c] = g * yH + yB;

    auto yL = g * yB + s2[c];
    s2[c] = g * yB + yL;

    if (type == Type::allpass)
        return yL - R2 * yB + yH;

    auto yH2 = ((type == Type::lowpass ? yL : yH) - (R2 + g) * s3[c] - s4[c]) * h;

    auto yB2 = g * yH2 + s3[c];
    s3[c] = g * yH2 + yB2;

    auto yL2 = g * yB2 + s4[c];
    s4[c] = g * yB2 + yL2;

    return type == Type::lowpass ? yL2 : yH2;
}

template <typename T>
void LinkwitzRiley<T>::processSample (int channel, T in, T& low, T& high) noexcept
{
    const auto c = (size_t) channel;
    auto yH = (in - (R2 + g) * s1[c] - s2[c]) * h;

    auto yB = g * yH + s1[c];
    s1[c] = g * yH + yB;

    auto yL = g * yB + s2[c];
    s2[c] = g * yB + yL;

    auto yH2 = (yL - (R2 + g) * s3[c] - s4[c]) * h;

    auto yB2 = g * yH2 + s3[c];
    s3[c] = g * yH2 + yB2;

    auto yL2 = g * yB2 + s4[c];
    s4[c] = g * yB2 + yL2;

    low = yL2;
    high = yL - R2 * yB + yH - yL2;
}

template class LinkwitzRiley<float>;
template class LinkwitzRiley<double>;

//==============================================================================
// The FFT.

using Complex = std::complex<float>;

struct FFT::Engine
{
    virtual ~Engine() = default;
    virtual void perform (const Complex* in, Complex* out, bool inverse) noexcept = 0;
    virtual void realForward (float* data, bool ignoreNegativeFreqs) noexcept = 0;
    virtual void realInverse (float* data) noexcept = 0;

    // One thread at a time (the scratch space is the engine's own).
    struct Hold
    {
        explicit Hold (std::atomic_flag& f) : flag (f) { while (flag.test_and_set (std::memory_order_acquire)) {} }
        ~Hold() { flag.clear (std::memory_order_release); }
        std::atomic_flag& flag;
    };
    std::atomic_flag busy = ATOMIC_FLAG_INIT;
};

namespace
{
#if defined (__APPLE__)
// Apple's vDSP, called as JUCE calls it on the Mac.
struct VdspEngine final : FFT::Engine
{
    explicit VdspEngine (int orderToUse)
        : order ((vDSP_Length) orderToUse),
          setup (vDSP_create_fftsetup (order, 2)),
          forwardScale (0.5f),
          inverseScale (1.0f / (float) (1 << orderToUse))
    {}

    ~VdspEngine() override
    {
        if (setup != nullptr) vDSP_destroy_fftsetup (setup);
    }

    static DSPSplitComplex split (Complex* d) noexcept
    {
        return { reinterpret_cast<float*> (d), reinterpret_cast<float*> (d) + 1 };
    }

    void perform (const Complex* in, Complex* out, bool inverse) noexcept override
    {
        const int size = 1 << order;
        DSPSplitComplex si (split (const_cast<Complex*> (in)));
        DSPSplitComplex so (split (out));
        vDSP_fft_zop (setup, &si, 2, &so, 2, order, inverse ? kFFTDirection_Inverse : kFFTDirection_Forward);
        float factor = inverse ? inverseScale : forwardScale * 2.0f;
        vDSP_vsmul ((float*) out, 1, &factor, (float*) out, 1, (size_t) (size << 1));
    }

    void realForward (float* data, bool ignoreNegativeFreqs) noexcept override
    {
        const int size = 1 << order;
        auto* inout = reinterpret_cast<Complex*> (data);
        auto s (split (inout));
        data[size] = 0.0f;
        vDSP_fft_zrip (setup, &s, 2, order, kFFTDirection_Forward);
        vDSP_vsmul (data, 1, &forwardScale, data, 1, (size_t) (size << 1));

        // vDSP keeps the Nyquist bin's real part in DC's imaginary part.
        int i = size >> 1;
        inout[i++] = { inout[0].imag(), 0.0 };
        inout[0] = { inout[0].real(), 0.0 };
        if (! ignoreNegativeFreqs)
            for (; i < size; ++i) inout[i] = std::conj (inout[size - i]);
    }

    void realInverse (float* data) noexcept override
    {
        const int size = 1 << order;
        auto* inout = reinterpret_cast<Complex*> (data);
        auto s (split (inout));
        if (size != 1) inout[0] = Complex (inout[0].real(), inout[size >> 1].real());
        vDSP_fft_zrip (setup, &s, 2, order, kFFTDirection_Inverse);
        vDSP_vsmul (data, 1, &inverseScale, data, 1, (size_t) (size << 1));
        vDSP_vclr (data + size, 1, (size_t) size);
    }

    vDSP_Length order;
    FFTSetup setup;
    float forwardScale, inverseScale;
};
#endif

// Kalibre's own mixed-radix FFT, step for step as JUCE's own (its "fallback",
// the one JUCE uses on Windows and Linux): the same twiddles, factors and
// butterflies, so the same roundings.
struct OwnEngine final : FFT::Engine
{
    struct Config
    {
        Config (int n, bool inv) : fftSize (n), inverse (inv), twiddles ((size_t) n)
        {
            const auto inverseFactor = (inverse ? 2.0 : -2.0) * 3.141592653589793238 / (double) fftSize;
            if (fftSize <= 4)
            {
                for (int i = 0; i < fftSize; ++i)
                {
                    const auto phase = i * inverseFactor;
                    twiddles[(size_t) i] = { (float) std::cos (phase), (float) std::sin (phase) };
                }
            }
            else
            {
                for (int i = 0; i < fftSize / 4; ++i)
                {
                    const auto phase = i * inverseFactor;
                    twiddles[(size_t) i] = { (float) std::cos (phase), (float) std::sin (phase) };
                }
                for (int i = fftSize / 4; i < fftSize / 2; ++i)
                {
                    const auto other = twiddles[(size_t) (i - fftSize / 4)];
                    twiddles[(size_t) i] = { inverse ? -other.imag() : other.imag(),
                                             inverse ? other.real() : -other.real() };
                }
                twiddles[(size_t) (fftSize / 2)].real (-1.0f);
                twiddles[(size_t) (fftSize / 2)].imag (0.0f);
                for (int i = fftSize / 2; i < fftSize; ++i)
                {
                    const auto index = fftSize / 2 - (i - fftSize / 2);
                    twiddles[(size_t) i] = std::conj (twiddles[(size_t) index]);
                }
            }

            const auto root = (int) std::sqrt ((double) fftSize);
            int divisor = 4, n2 = fftSize;
            for (auto& f : factors)
            {
                while ((n2 % divisor) != 0)
                {
                    if (divisor == 2) divisor = 3;
                    else if (divisor == 4) divisor = 2;
                    else divisor += 2;
                    if (divisor > root) divisor = n2;
                }
                n2 /= divisor;
                f.radix = divisor;
                f.length = n2;
            }
        }

        struct Factor { int radix, length; };

        void perform (const Complex* in, Complex* out) const noexcept { perform (in, out, 1, 1, factors.data()); }

        void perform (const Complex* in, Complex* out, int stride, int strideIn, const Factor* facs) const noexcept
        {
            const auto factor = *facs++;
            auto* originalOut = out;
            auto* outEnd = out + factor.radix * factor.length;

            if (stride == 1 && factor.radix <= 5)
            {
                for (int i = 0; i < factor.radix; ++i)
                    perform (in + stride * strideIn * i, out + i * factor.length, stride * factor.radix, strideIn, facs);
                butterfly (factor, out, stride);
                return;
            }

            if (factor.length == 1)
            {
                do
                {
                    *out++ = *in;
                    in += stride * strideIn;
                }
                while (out < outEnd);
            }
            else
            {
                do
                {
                    perform (in, out, stride * factor.radix, strideIn, facs);
                    in += stride * strideIn;
                    out += factor.length;
                }
                while (out < outEnd);
            }
            butterfly (factor, originalOut, stride);
        }

        void butterfly (const Factor factor, Complex* data, int stride) const noexcept
        {
            switch (factor.radix)
            {
                case 1: return;
                case 2: butterfly2 (data, stride, factor.length); return;
                case 4: butterfly4 (data, stride, factor.length); return;
                default: break;
            }
            // Any other radix (never, for sizes that are powers of two): JUCE's general one.
            std::array<Complex, 64> scratch {};
            assert (factor.radix <= (int) scratch.size());
            for (int i = 0; i < factor.length; ++i)
            {
                for (int k = i, q1 = 0; q1 < factor.radix; ++q1)
                {
                    scratch[(size_t) q1] = data[k];
                    k += factor.length;
                }
                for (int k = i, q1 = 0; q1 < factor.radix; ++q1)
                {
                    int twiddleIndex = 0;
                    data[k] = scratch[0];
                    for (int q = 1; q < factor.radix; ++q)
                    {
                        twiddleIndex += stride * k;
                        if (twiddleIndex >= fftSize) twiddleIndex -= fftSize;
                        data[k] += scratch[(size_t) q] * twiddles[(size_t) twiddleIndex];
                    }
                    k += factor.length;
                }
            }
        }

        void butterfly2 (Complex* data, const int stride, const int length) const noexcept
        {
            auto* dataEnd = data + length;
            const auto* tw = twiddles.data();
            for (int i = length; --i >= 0;)
            {
                auto s = *dataEnd;
                s *= (*tw);
                tw += stride;
                *dataEnd++ = *data - s;
                *data++ += s;
            }
        }

        void butterfly4 (Complex* data, const int stride, const int length) const noexcept
        {
            const auto lengthX2 = length * 2, lengthX3 = length * 3;
            const auto strideX2 = stride * 2, strideX3 = stride * 3;
            const auto* twiddle1 = twiddles.data();
            const auto* twiddle2 = twiddle1;
            const auto* twiddle3 = twiddle1;

            for (int i = length; --i >= 0;)
            {
                const auto s0 = data[length] * *twiddle1;
                const auto s1 = data[lengthX2] * *twiddle2;
                const auto s2 = data[lengthX3] * *twiddle3;
                auto s3 = s0;   s3 += s2;
                auto s4 = s0;   s4 -= s2;
                auto s5 = *data; s5 -= s1;

                *data += s1;
                data[lengthX2] = *data;
                data[lengthX2] -= s3;
                twiddle1 += stride;
                twiddle2 += strideX2;
                twiddle3 += strideX3;
                *data += s3;

                if (inverse)
                {
                    data[length] = { s5.real() - s4.imag(), s5.imag() + s4.real() };
                    data[lengthX3] = { s5.real() + s4.imag(), s5.imag() - s4.real() };
                }
                else
                {
                    data[length] = { s5.real() + s4.imag(), s5.imag() - s4.real() };
                    data[lengthX3] = { s5.real() - s4.imag(), s5.imag() + s4.real() };
                }
                ++data;
            }
        }

        const int fftSize;
        const bool inverse;
        std::array<Factor, 32> factors {};
        std::vector<Complex> twiddles;
    };

    explicit OwnEngine (int order)
        : size (1 << order), forward (size, false), backward (size, true), scratch ((size_t) size)
    {}

    void performLocked (const Complex* in, Complex* out, bool inverse) const noexcept
    {
        if (size == 1) { *out = *in; return; }
        if (inverse)
        {
            backward.perform (in, out);
            const float scale = 1.0f / (float) size;
            for (int i = 0; i < size; ++i) out[i] *= scale;
        }
        else
            forward.perform (in, out);
    }

    void perform (const Complex* in, Complex* out, bool inverse) noexcept override
    {
        if (size == 1) { *out = *in; return; }
        const Hold hold (busy);
        performLocked (in, out, inverse);
    }

    void realForward (float* data, bool) noexcept override
    {
        if (size == 1) return;
        const Hold hold (busy);
        for (int i = 0; i < size; ++i) scratch[(size_t) i] = { data[i], 0 };
        performLocked (scratch.data(), reinterpret_cast<Complex*> (data), false);
    }

    void realInverse (float* data) noexcept override
    {
        if (size == 1) return;
        const Hold hold (busy);
        auto* in = reinterpret_cast<Complex*> (data);
        for (int i = size >> 1; i < size; ++i) in[i] = std::conj (in[size - i]);
        performLocked (in, scratch.data(), true);
        for (int i = 0; i < size; ++i)
        {
            data[i] = scratch[(size_t) i].real();
            data[i + size] = scratch[(size_t) i].imag();
        }
    }

    const int size;
    const Config forward, backward;
    std::vector<Complex> scratch;
};
} // namespace

FFT::FFT (int order, bool ownEverywhere)
    : size (1 << order)
{
   #if defined (__APPLE__)
    if (! ownEverywhere) { engine = std::make_unique<VdspEngine> (order); return; }
   #endif
    (void) ownEverywhere;
    engine = std::make_unique<OwnEngine> (order);
}

FFT::~FFT() = default;

void FFT::perform (const Complex* in, Complex* out, bool inverse) const noexcept
{
    engine->perform (in, out, inverse);
}

void FFT::performRealOnlyForwardTransform (float* data, bool ignoreNegativeFreqs) const noexcept
{
    engine->realForward (data, ignoreNegativeFreqs);
}

void FFT::performRealOnlyInverseTransform (float* data) const noexcept
{
    engine->realInverse (data);
}

void FFT::performFrequencyOnlyForwardTransform (float* data, bool ignoreNegativeFreqs) const noexcept
{
    if (size == 1) return;
    performRealOnlyForwardTransform (data, ignoreNegativeFreqs);
    const auto* out = reinterpret_cast<const Complex*> (data);
    const auto limit = ignoreNegativeFreqs ? (size / 2) + 1 : size;
    for (int i = 0; i < limit; ++i) data[i] = std::abs (out[i]);
    std::memset (data + limit, 0, (size_t) (size * 2 - limit) * sizeof (float));
}

//==============================================================================
// LagrangeInterpolator: JUCE 9.0.5's juce_GenericInterpolator.h and
// juce_LagrangeInterpolator.cpp, step for step.
namespace
{
template <int k> struct LagrangeStep { static inline void calc (float& a, float b) noexcept { a *= b * (1.0f / k); } };
template <> struct LagrangeStep<0> { static inline void calc (float&, float) noexcept {} };

template <int k> float lagrangeCoefficient (float input, float offset) noexcept
{
    LagrangeStep<0 - k>::calc (input, -2.0f - offset);
    LagrangeStep<1 - k>::calc (input, -1.0f - offset);
    LagrangeStep<2 - k>::calc (input,  0.0f - offset);
    LagrangeStep<3 - k>::calc (input,  1.0f - offset);
    LagrangeStep<4 - k>::calc (input,  2.0f - offset);
    return input;
}

// Not inlined, as JUCE's valueAtOffset isn't (it's in JUCE's own file): a compiler that fuses
// multiplies and adds (CI's Xcode 16) then fuses both the same way, so the samples are JUCE's
// to the last bit whatever it does (Build 905: 14 of 91,800 apart when this was inlined, though
// its test then read past its input too, Build 906, which may have been why).
#if defined (_MSC_VER)
__declspec (noinline)
#else
__attribute__ ((noinline))
#endif
float lagrangeAt (const float* inputs, float offset, int index) noexcept
{
    float result = 0.0f;
    result += lagrangeCoefficient<0> (inputs[index], offset); if (++index == 5) index = 0;
    result += lagrangeCoefficient<1> (inputs[index], offset); if (++index == 5) index = 0;
    result += lagrangeCoefficient<2> (inputs[index], offset); if (++index == 5) index = 0;
    result += lagrangeCoefficient<3> (inputs[index], offset); if (++index == 5) index = 0;
    result += lagrangeCoefficient<4> (inputs[index], offset);
    return result;
}
} // namespace

void LagrangeInterpolator::reset() noexcept
{
    indexBuffer = 0;
    subSamplePos = 1.0;
    std::fill (std::begin (last), std::end (last), 0.0f);
}

template <typename Combine, typename Push>
void LagrangeInterpolator::run (double speedRatio, float* out, int numOut, Combine combine, Push pushSample)
{
    auto pos = subSamplePos;
    for (int i = 0; i < numOut; ++i)
    {
        while (pos >= 1.0)
        {
            pushSample();
            pos -= 1.0;
        }
        *out = combine (*out, lagrangeAt (last, (float) pos, indexBuffer));
        ++out;
        pos += speedRatio;
    }
    subSamplePos = pos;
}

template <typename Combine>
int LagrangeInterpolator::runFrom (double speedRatio, const float* in, float* out, int numOut, int available, int wrap, Combine combine)
{
    const auto* originalIn = in;
    bool exceeded = false;
    auto pushSample = [&]
    {
        if (exceeded) { push (0.0f); return; }
        push (*in++);
        if (--available <= 0)
        {
            if (wrap > 0) { in -= wrap; available += wrap; }
            else exceeded = true;
        }
    };
    run (speedRatio, out, numOut, combine, pushSample);
    if (wrap == 0) return (int) (in - originalIn);
    return ((int) (in - originalIn) + wrap) % wrap;
}

int LagrangeInterpolator::process (double speedRatio, const float* in, float* out, int numOut) noexcept
{
    int used = 0;
    run (speedRatio, out, numOut, [] (float, float v) { return v; }, [this, in, &used] { push (in[used++]); });
    return used;
}

int LagrangeInterpolator::process (double speedRatio, const float* in, float* out, int numOut, int available, int wrapAround) noexcept
{
    return runFrom (speedRatio, in, out, numOut, available, wrapAround, [] (float, float v) { return v; });
}

int LagrangeInterpolator::processAdding (double speedRatio, const float* in, float* out, int numOut, float gain) noexcept
{
    int used = 0;
    run (speedRatio, out, numOut, [gain] (float old, float v) { return old + gain * v; }, [this, in, &used] { push (in[used++]); });
    return used;
}

int LagrangeInterpolator::processAdding (double speedRatio, const float* in, float* out, int numOut, int available, int wrapAround, float gain) noexcept
{
    return runFrom (speedRatio, in, out, numOut, available, wrapAround, [gain] (float old, float v) { return old + gain * v; });
}

} // namespace kf::dsp
