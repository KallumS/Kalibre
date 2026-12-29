/*
    Resampler - a sound brought to another sample rate, and one read at a changing speed, as
    tape is (decision 0218).

    Each new sample is worked out from 192 of the old ones (more when the new rate is lower), by
    a sinc weighted with a Kaiser window: the sound up to about 20 kHz is kept, at 44.1 kHz and
    up, and what's too high for the new rate is taken out first, not folded back down as wrong
    notes. Nothing comes late: a sound's moments stay where they were, to the sample.

    Its numbers are measured in Tests/App/TestResampling.cpp. Making one, and reading, may
    allocate: for a background or the message thread, not the audio thread; LiveReader is
    the audio thread's. The Lagrange
    resampler (Dsp.h), five samples a point, is quicker and far rougher.
*/

#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace kf::dsp
{

// The weights for every place between two samples: `phases` rows of `taps`, and one more.
class SincBank
{
public:
    // `cut`: the highest frequency kept, as a part of the input's highest (1 when the rate isn't going down).
    SincBank (double cut, int phases);
    // The same, with its reach (zero crossings each side), its stopband (dB) and where its slope's
    // middle is (as a part of `cut`) chosen.
    SincBank (double cut, int phases, double reach, double stopband, double middle);
    int taps() const noexcept { return tapCount; }
    int phases() const noexcept { return phaseCount; }
    const float* row (int phase) const noexcept { return weights.data() + (std::size_t) phase * (std::size_t) tapCount; }

private:
    int tapCount, phaseCount;
    std::vector<float> weights;
};

// One rate to another.
class Resampler
{
public:
    Resampler (double inRate, double outRate);
    // How many samples `in` of them become: none lost at the end.
    std::int64_t outputFor (std::int64_t in) const noexcept;
    // out[i] is the sound at i / outRate seconds; before and after the input is silence.
    void process (const float* in, std::int64_t inCount, float* out, std::int64_t outCount) const;
    // The same, a part at a time, to the bit (0246): out[i] is sample outStart + i of the whole, `in`
    // the input from its sample inStart on, holding at least inputFor()'s [first, second) (what's
    // before the input or after its end is silence, as above).
    void processPart (const float* in, std::int64_t inStart, std::int64_t inCount, float* out, std::int64_t outStart, std::int64_t outCount) const;
    std::pair<std::int64_t, std::int64_t> inputFor (std::int64_t outStart, std::int64_t outCount) const noexcept;

private:
    double ratio;                           // input samples to each output one
    std::int64_t step = 0, whole = 0;       // the same as step / whole, exactly, when the rates are whole numbers
    std::unique_ptr<SincBank> bank;
};

// Read at any place and speed, sample by sample.
class VarispeedReader
{
public:
    // The sound at `position` (in samples) of each channel, being read at `speed` (1 its own; its sign doesn't matter).
    void read (const float* const* in, int channels, std::int64_t inCount, double position, double speed, float* out);

private:
    std::map<int, std::unique_ptr<SincBank>> banks;   // by speed, in steps of about 3%
    std::vector<float> between;
};

// Read at any place and speed on the audio thread (a sampler's keys): nothing is made and nothing
// waited for as it plays. For that it's got ready when the sound's loaded, with copies of it an
// octave lower each, for reading it fast; and it weighs fewer samples than VarispeedReader: what
// it adds is some 90 dB down in Fine, 65 in Light (for grains, many at once).
class LiveReader
{
public:
    enum class Quality { fine, light };
    // Not for the audio thread: the sound (which has to stay where it is, and as it is, while it's read).
    void prepare (const float* const* in, int channels, std::int64_t count);
    void clear();
    // The sound at `position`, as it's read at `speed`. A sound that goes round (`loopFrom` its first
    // sample, its last the sound's own last) has its other end's samples past an end, not silence.
    void read (double position, double speed, float* out, Quality = Quality::fine, double loopFrom = -1.0) const noexcept;

private:
    struct Level { std::vector<const float*> in; std::int64_t count = 0; };
    std::vector<Level> levels;
    std::vector<std::vector<float>> copies;
    const std::vector<SincBank>* fine = nullptr;    // everyone's, made once: by the speed, twelve steps to the octave
    const std::vector<SincBank>* light = nullptr;
};

} // namespace kf::dsp
