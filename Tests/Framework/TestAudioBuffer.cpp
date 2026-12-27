// kf::audio::Buffer (decision 0199, layer 3): it behaves as JUCE's AudioBuffer did. Its match with
// JUCE's own, sample for sample, is proved in the app's tests (Tests/App/TestJuceGone.cpp).
#include "Check.h"
#include "AudioBuffer.h"

#include <cmath>
#include <limits>
#include <vector>

using kf::audio::Buffer;

TEST ("audio buffer (0199, layer 3): made with room, cleared to silence and marked so; writing unmarks it; a marked one skips clear, gain and reverse")
{
    Buffer<float> b (2, 8);
    CHECK_EQ (b.getNumChannels(), 2);
    CHECK_EQ (b.getNumSamples(), 8);
    CHECK (! b.hasBeenCleared());
    b.clear();
    CHECK (b.hasBeenCleared());
    CHECK_EQ (b.getSample (1, 7), 0.0f);
    b.getWritePointer (0)[3] = 0.5f;
    CHECK (! b.hasBeenCleared());
    b.applyGain (0.5f);
    CHECK_EQ (b.getSample (0, 3), 0.25f);
    b.clear (0, 8);   // all of it: marked
    CHECK (b.hasBeenCleared());
    b.setSample (1, 2, 1.0f);
    b.clear (0, 4);   // not all of it: not marked
    CHECK (! b.hasBeenCleared());
    CHECK_EQ (b.getSample (1, 2), 0.0f);
    // Marked cleared, though a sample isn't silence (written through a pointer kept from before):
    // clear and gain leave it, as JUCE's do.
    auto* kept = b.getWritePointer (0);
    b.clear();
    kept[0] = 0.75f;
    b.applyGain (0.0f);
    b.clear();
    CHECK_EQ (b.getSample (0, 0), 0.75f);
    b.setNotClear();
    b.clear();
    CHECK_EQ (b.getSample (0, 0), 0.0f);
}

TEST ("audio buffer (0199, layer 3): adding to a marked one copies; copying a marked one clears; ramps, magnitude, RMS and reverse by JUCE's sums")
{
    Buffer<float> a (1, 4), b (1, 4);
    a.clear();
    b.clear();
    for (int i = 0; i < 4; ++i) b.setSample (0, i, (float) (i + 1));
    a.addFrom (0, 0, b, 0, 0, 4, 2.0f);     // a was marked: a copy times 2
    CHECK_EQ (a.getSample (0, 3), 8.0f);
    a.addFrom (0, 0, b, 0, 0, 4);           // now added
    CHECK_EQ (a.getSample (0, 3), 12.0f);
    Buffer<float> silent (1, 4);
    silent.clear();
    a.addFrom (0, 0, silent, 0, 0, 4);      // a marked source adds nothing
    CHECK_EQ (a.getSample (0, 0), 3.0f);
    a.copyFrom (0, 1, silent, 0, 0, 2);     // a marked source copied: silence there
    CHECK_EQ (a.getSample (0, 1), 0.0f);
    CHECK_EQ (a.getSample (0, 3), 12.0f);
    CHECK (! a.hasBeenCleared());

    Buffer<float> r (1, 4);
    r.clear();
    const float ones[] { 1, 1, 1, 1 };
    r.copyFromWithRamp (0, 0, ones, 4, 0.0f, 1.0f);   // 0, 0.25, 0.5, 0.75: the last gain short of the end
    CHECK_EQ (r.getSample (0, 0), 0.0f);
    CHECK_EQ (r.getSample (0, 3), 0.75f);
    CHECK_EQ (r.getMagnitude (0, 4), 0.75f);
    CHECK_EQ (r.findMinMax (0, 0, 4).getStart(), 0.0f);
    r.reverse (0, 4);
    CHECK_EQ (r.getSample (0, 0), 0.75f);
    r.setSample (0, 0, -2.0f);
    CHECK_EQ (r.getMagnitude (0, 0, 4), 2.0f);
    Buffer<float> rms (1, 2);
    rms.setSample (0, 0, 3.0f);
    rms.setSample (0, 1, 4.0f);
    CHECK (std::abs (rms.getRMSLevel (0, 0, 2) - std::sqrt (12.5f)) < 1e-6f);
    rms.clear();
    CHECK_EQ (rms.getRMSLevel (0, 0, 2), 0.0f);
}

TEST ("audio buffer (0199, layer 3): resized keeping what's there or not, its room reused when asked; pointing at someone else's, which a copy shares; float to double")
{
    Buffer<float> b (2, 4);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) b.setSample (c, i, (float) (c * 10 + i));
    b.setSize (3, 6, true, true);   // kept, the rest silence
    CHECK_EQ (b.getSample (1, 3), 13.0f);
    CHECK_EQ (b.getSample (1, 5), 0.0f);
    CHECK_EQ (b.getSample (2, 0), 0.0f);
    const auto* before = b.getReadPointer (0);
    b.setSize (2, 3, true, false, true);   // smaller, room reused: the same samples, the same place
    CHECK (b.getReadPointer (0) == before);
    CHECK_EQ (b.getSample (1, 2), 12.0f);
    b.clear();
    b.setSize (1, 2, false, false, true);   // not kept, reused, and it was marked: silence
    CHECK_EQ (b.getSample (0, 1), 0.0f);

    std::vector<float> left { 1, 2, 3, 4 }, right { 5, 6, 7, 8 };
    float* channels[] { left.data(), right.data() };
    Buffer<float> theirs (channels, 2, 1, 3);   // from their second sample
    CHECK_EQ (theirs.getSample (1, 0), 6.0f);
    Buffer<float> shared (theirs);              // a copy of one pointing at theirs points there too
    shared.setSample (0, 0, 9.0f);
    CHECK_EQ (left[1], 9.0f);
    Buffer<float> own (2, 2);
    own.setSample (0, 0, 1.0f);
    Buffer<float> copied (own);                  // a copy of one with its own room has its own
    copied.setSample (0, 0, 2.0f);
    CHECK_EQ (own.getSample (0, 0), 1.0f);
    CHECK (copied != own);

    Buffer<double> wide;
    wide.makeCopyOf (theirs);
    CHECK_EQ (wide.getNumSamples(), 3);
    CHECK_EQ (wide.getSample (0, 0), 9.0);
    Buffer<float> moved (std::move (copied));
    CHECK_EQ (moved.getSample (0, 0), 2.0f);
    CHECK_EQ (copied.getNumChannels(), 0);
}

TEST ("audio buffer (0199, layer 3): its room reused for fewer channels but longer ones holds every sample of them (CI's Mac crashed: JUCE's byte sum counts its channel list, Kalibre's room doesn't)")
{
    // 3 channels of 1 sample: by JUCE's sum, room enough for 1 channel of 4; by the samples, 3.
    Buffer<float> b (3, 1);
    b.setSize (1, 4, false, false, true);
    CHECK (b.samplesHeld() >= 4);
    for (int i = 0; i < 4; ++i) b.setSample (0, i, (float) i + 1.0f);
    CHECK_EQ (b.getSample (0, 3), 4.0f);
    // Every way round, every room each channel's samples need.
    for (int c = 1; c <= 4; ++c)
        for (int n = 1; n <= 40; ++n)
            for (int c2 = 1; c2 <= 4; ++c2)
                for (int n2 = 1; n2 <= 40; ++n2)
                {
                    Buffer<double> d (c, n);
                    d.setSize (c2, n2, false, false, true);
                    // The last channel's end, inside the room held.
                    const auto* first = d.getReadPointer (0);
                    if (d.getReadPointer (c2 - 1) + n2 > first + d.samplesHeld()) { CHECK (false); return; }
                }
}

// A plug-in's sound is looked at as it comes out: no sample infinite, not a number, or too big to be sound (0239).
TEST ("audio buffer: whether every sample is within a limit, either side of nothing; what isn't a number never is")
{
    using namespace kf::audio;
    std::vector<float> x (37, 0.5f);
    CHECK (vec::allWithin (x.data(), 37, 1000.0f));
    CHECK (vec::allWithin (x.data(), 0, 1000.0f));
    const float over = std::nextafter (1000.0f, 2000.0f), inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
    for (std::size_t at : { std::size_t (0), std::size_t (17), std::size_t (36) })
    {
        for (float fine : { 1000.0f, -1000.0f, 0.0f, -0.0f, 1.0e-40f }) { x[at] = fine; CHECK (vec::allWithin (x.data(), 37, 1000.0f)); }
        for (float bad : { over, -over, 4.86e30f, -4.86e30f, inf, -inf, nan, -nan }) { x[at] = bad; CHECK (! vec::allWithin (x.data(), 37, 1000.0f)); }
        x[at] = 0.5f;
    }
}
