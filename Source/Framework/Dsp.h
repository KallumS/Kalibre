/*
    Dsp - Kalibre's own few sound-shaping parts (stage 6, 0199 layer 3), in
    place of JUCE's juce_dsp: a Linkwitz-Riley crossover (the Multiband's and
    Container's bands) and an FFT (the Stereo Split's frequency split, the
    panels' spectra). Each does JUCE's arithmetic in JUCE's order, so the
    sound is the same to the last bit (TestJuceGone.cpp). On the Mac the FFT
    is Apple's vDSP, as JUCE's is there; elsewhere a mixed-radix FFT of
    Kalibre's own, as JUCE's own one.
*/

#pragma once

#include <atomic>
#include <complex>
#include <memory>
#include <vector>

namespace kf::dsp
{

// Two second-order sections in series (24 dB an octave); low and high add up
// to an all-pass. Set the rate and channels with prepare() (allocates); then
// processSample() on the audio thread neither allocates nor locks.
template <typename T>
class LinkwitzRiley
{
public:
    enum class Type { lowpass, highpass, allpass };   // JUCE's order

    LinkwitzRiley() { update(); }

    void setType (Type t) noexcept { type = t; }
    Type getType() const noexcept { return type; }
    void setCutoffFrequency (T hz);
    T getCutoffFrequency() const noexcept { return cutoff; }

    void prepare (double sampleRate, int channels);
    void reset() noexcept;

    T processSample (int channel, T in) noexcept;
    // Both bands from one input: low the low-pass, high what's left of the all-pass.
    void processSample (int channel, T in, T& low, T& high) noexcept;

private:
    void update();
    T g {}, R2 {}, h {};
    std::vector<T> s1, s2, s3, s4;
    double rate = 44100.0;
    T cutoff = (T) 2000.0;
    Type type = Type::lowpass;
};

// An FFT of 2^order points. Real data is laid out as JUCE's: 2 * size floats,
// the input in the first half; out come interleaved complex pairs. One
// thread at a time per FFT (a second waits, as JUCE's own does).
class FFT
{
public:
    // `ownEverywhere`: Kalibre's own mixed-radix FFT on the Mac too, not vDSP (tests).
    explicit FFT (int order, bool ownEverywhere = false);
    ~FFT();
    FFT (const FFT&) = delete;
    FFT& operator= (const FFT&) = delete;

    int getSize() const noexcept { return size; }

    void perform (const std::complex<float>* in, std::complex<float>* out, bool inverse) const noexcept;
    void performRealOnlyForwardTransform (float* data, bool ignoreNegativeFreqs = false) const noexcept;
    void performRealOnlyInverseTransform (float* data) const noexcept;
    // Magnitudes in place of the complex results.
    void performFrequencyOnlyForwardTransform (float* data, bool ignoreNegativeFreqs = false) const noexcept;

    struct Engine;

private:
    std::unique_ptr<Engine> engine;
    int size;
};

} // namespace kf::dsp
